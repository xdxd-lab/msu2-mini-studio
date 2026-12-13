#include "msu2app/flash.hpp"

#include <algorithm>
#include <array>
#include <deque>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void check(bool condition, const char* description) {
    if (!condition) throw std::runtime_error(description);
}
template<class Fn> void throws(Fn&& fn, const char* contains) {
    try { fn(); }
    catch (const std::exception& e) {
        if (std::string(e.what()).find(contains) != std::string::npos) return;
        throw std::runtime_error(std::string("unexpected exception: ") + e.what());
    }
    throw std::runtime_error(std::string("expected exception containing: ") + contains);
}

struct FakeFlash final : msu2::Transport {
    std::vector<std::uint8_t> memory = std::vector<std::uint8_t>(msu2app::flash_total_bytes, 0xAA);
    std::array<std::uint8_t, 256> staging{};
    std::deque<std::uint8_t> incoming;
    std::vector<std::vector<std::uint8_t>> writes;
    bool suppress_erase = false;
    bool suppress_commit = false;
    bool corrupt_reads_after_commit = false;
    bool wrong_read_address = false;
    bool wrong_erase_reply = false;
    bool disconnect_commit = false;
    std::size_t fragment = 2;
    std::size_t read_calls = 0;
    unsigned commits = 0;
    unsigned erase_unit_pages = 1;

    void discard_input() override { incoming.clear(); }
    std::size_t read(std::uint8_t* out, std::size_t size, msu2::Milliseconds) override {
        ++read_calls;
        const auto count = std::min({size, fragment, incoming.size()});
        for (std::size_t i = 0; i < count; ++i) { out[i] = incoming.front(); incoming.pop_front(); }
        return count;
    }
    void reply(const std::uint8_t* bytes) { incoming.insert(incoming.end(), bytes, bytes + 6); }
    void write_all(const std::uint8_t* bytes, std::size_t size, msu2::Milliseconds) override {
        writes.emplace_back(bytes, bytes + size);
        check(size % 6 == 0, "fake received incomplete command");
        for (std::size_t i = 0; i < size; i += 6) {
            const auto* c = bytes + i;
            if (c[0] == 4) {
                check(c[1] < 64, "staging index out of range");
                std::copy_n(c + 2, 4, staging.begin() + c[1] * 4);
            } else if (c[0] == 3 && c[1] == 2) {
                const auto page = (unsigned(c[2]) << 8) | c[3];
                const auto count = (unsigned(c[4]) << 8) | c[5];
                const auto unit = erase_unit_pages;
                check(unit && msu2app::flash_total_pages % unit == 0, "invalid fake erase unit");
                check(count && page + count <= msu2app::flash_total_pages, "invalid fake erase range");
                const auto first = page / unit * unit;
                const auto end = (page + count + unit - 1) / unit * unit;
                std::fill(memory.begin() + first * 256, memory.begin() + end * 256, 0xFF);
                if (!suppress_erase) {
                    auto response = msu2::Command{3, 2, c[2], c[3], c[4], c[5]};
                    if (wrong_erase_reply) response[1] = 99;
                    reply(response.data());
                }
            } else if (c[0] == 3 && c[1] == 3) {
                if (disconnect_commit) throw std::runtime_error("simulated USB disconnect");
                const auto page = (unsigned(c[2]) << 16) | (unsigned(c[3]) << 8) | c[4];
                check(c[5] == 1, "commit must be one page");
                std::copy(staging.begin(), staging.end(), memory.begin() + page * 256);
                ++commits;
                if (!suppress_commit) reply(c);
            } else if (c[0] == 3 && c[1] == 0) {
                const auto address = (unsigned(c[2]) << 16) | (unsigned(c[3]) << 8) | c[4];
                msu2::Command response{3, 0, c[2], c[3], c[4], memory.at(address)};
                if (wrong_read_address) response[4] ^= 1;
                if (corrupt_reads_after_commit && commits) response[5] ^= 1;
                reply(response.data());
            } else if (c[0] == 2 && c[1] == 3) reply(c);
        }
    }
};

msu2app::FlashPlan plan_at(std::uint32_t page) {
    std::vector<std::uint8_t> bytes(msu2app::flash_image_bytes);
    for (std::size_t i = 0; i < bytes.size(); ++i) bytes[i] = static_cast<std::uint8_t>((i * 17 + 31) & 255);
    return msu2app::make_flash_plan(std::move(bytes), page);
}
// Success fixtures reply immediately, but host scheduling (especially ASan)
// must not turn a valid fragmented reply into an accidental timeout.
constexpr msu2::Milliseconds success_timeout{1000};
constexpr msu2::Milliseconds expected_timeout{2};
msu2app::FlashOptions success_options(bool verify = true) {
    msu2app::FlashOptions options;
    options.io_timeout = success_timeout;
    options.erase_timeout = success_timeout;
    options.erase_settle = msu2::Milliseconds{0};
    options.verify_readback = verify;
    return options;
}
void test_encoding_and_validation() {
    using namespace msu2app;
    check(flash_erase_command(3826, 100) == msu2::Command{3, 2, 0x0E, 0xF2, 0, 100},
          "background erase wire bytes");
    check(flash_read_command(0x0EF201) == msu2::Command{3, 0, 0x0E, 0xF2, 1, 0},
          "read uses byte address, not page");
    auto plan = plan_at(3996);
    auto packet = flash_page_packet(plan, 99);
    check(packet.size() == 390, "one page is 65 commands");
    check(std::equal(packet.end() - 6, packet.end(), msu2::Command{3, 3, 0, 0x0F, 0xFF, 1}.begin()),
          "last legal page commit bytes");
    check(packet[0] == 4 && packet[1] == 0 && packet[378] == 4 && packet[379] == 63,
          "all 64 staging groups included");
    check(std::equal(packet.begin() + 2, packet.begin() + 6, plan.rgb565.begin() + 99 * 256),
          "RGB565 byte order preserved");
    throws([&] { flash_page_packet(plan, 100); }, "offset");
    throws([&] { make_flash_plan({}, 0); }, "25,600");
    throws([&] { make_flash_plan(std::vector<std::uint8_t>(25601), 0); }, "25,600");
    throws([&] { plan_at(3997); }, "capacity");
    throws([&] { plan_at(std::numeric_limits<std::uint32_t>::max()); }, "capacity");
    throws([&] { flash_erase_command(0, 0); }, "capacity");
    throws([&] { flash_read_command(flash_total_bytes); }, "capacity");
    FakeFlash fake;
    plan.start_page = 4095;
    throws([&] { execute_flash(fake, plan, success_options()); }, "capacity");
    check(fake.writes.empty(), "invalid edited plan must not touch transport");
    throws([&] { read_flash_bytes(fake, flash_total_bytes - 1, 2); }, "capacity");
    check(fake.writes.empty(), "invalid read must not touch transport");
}

// Model firmware rounding the host request outwards without restoring adjacent
// bytes. A successful image readback alone cannot distinguish these models.
void test_erase_granularity() {
    using namespace msu2app;
    struct Case {
        unsigned unit_pages, start, erased_begin, erased_end; // exclusive end
    };
    // Independent expected envelopes, in 256-byte host pages.
    const Case cases[] = {
        {1, 3826, 3826, 3926}, {2, 3826, 3826, 3926}, {2, 3827, 3826, 3928},
        {16, 3826, 3824, 3936}, {16, 3926, 3920, 4032},
        {128, 3826, 3712, 3968}, {256, 3826, 3584, 4096},
        {256, 0, 0, 256}, {256, 3996, 3840, 4096},
    };
    for (const auto& item : cases) {
        FakeFlash fake;
        fake.erase_unit_pages = item.unit_pages;
        const auto plan = plan_at(item.start);
        auto expected = fake.memory;
        std::fill(expected.begin() + item.erased_begin * 256,
                  expected.begin() + item.erased_end * 256, 0xFF);
        std::copy(plan.rgb565.begin(), plan.rgb565.end(), expected.begin() + item.start * 256);
        const auto result = execute_flash(fake, plan, success_options());
        check(result.erase_completed && !result.cancelled && result.pages_written == flash_image_pages &&
              result.bytes_verified == flash_image_bytes, "expected successful target readback");
        check(fake.memory == expected, "unexpected erase damage or target bytes");
        std::cout << "Fake erase unit=" << item.unit_pages * 256 << " start=" << item.start
                  << " extra pages before=" << item.start - item.erased_begin
                  << " after=" << item.erased_end - item.start - flash_image_pages << '\n';
    }
}

void test_roundtrip_and_display() {
    FakeFlash fake;
    const auto plan = plan_at(3826);
    std::vector<msu2app::FlashProgress> events;
    const auto result = msu2app::execute_flash(fake, plan, success_options(),
        [&](const auto& p) { events.push_back(p); });
    check(result.pages_written == 100 && result.bytes_verified == 25600 && !result.cancelled,
          "all pages must have response and every byte must read back");
    check(result.erase_started && result.erase_completed, "erase accounting");
    check(fake.writes.size() == 2 + 1 + 100 + 25600, "read probes, erase, commits, full readback");
    check(fake.writes[2] == std::vector<std::uint8_t>({3, 2, 14, 242, 0, 100}),
          "readback compatibility checked before erase");
    check(std::equal(plan.rgb565.begin(), plan.rgb565.end(), fake.memory.begin() + 3826 * 256),
          "fake external flash contains exact image");
    check(events.front().phase == msu2app::FlashPhase::preflight &&
          events.back().phase == msu2app::FlashPhase::complete, "progress phase sequence");
    check(fake.memory[3826 * 256 - 1] == 0xAA && fake.memory[3926 * 256] == 0xAA,
          "mock page erase does not exceed requested range (not a hardware assertion)");
    msu2app::display_flash_image(fake, 3826, success_timeout);
    check(fake.writes.back() == std::vector<std::uint8_t>({2, 0, 0, 0, 0, 0,
          2, 1, 0, 160, 0, 80, 2, 3, 0, 14, 242, 0}), "Flash display wire bytes");
    const auto last = msu2app::read_flash_bytes(fake, msu2app::flash_total_bytes - 1, 1,
                                               success_timeout);
    check(last == std::vector<std::uint8_t>{0xAA}, "last byte range valid");
}

void test_failure_and_cancellation() {
    const auto plan = plan_at(0);
    {
        FakeFlash fake;
        fake.suppress_erase = true;
        auto options = success_options(false); options.erase_timeout = expected_timeout;
        throws([&] { msu2app::execute_flash(fake, plan, options); }, "Flash erase response timeout");
        check(fake.writes.size() == 1 && fake.commits == 0, "erase timeout must stop without retry");
    }
    {
        FakeFlash fake;
        fake.wrong_erase_reply = true;
        auto options = success_options(false); options.erase_timeout = expected_timeout;
        throws([&] { msu2app::execute_flash(fake, plan, options); }, "response timeout");
        check(fake.commits == 0, "unrelated six-byte response cannot acknowledge erase");
    }
    {
        FakeFlash fake;
        fake.suppress_commit = true;
        auto options = success_options(false); options.io_timeout = expected_timeout;
        throws([&] { msu2app::execute_flash(fake, plan, options); }, "page 0 write response timeout");
        check(fake.commits == 1 && fake.writes.size() == 2, "uncertain page not automatically retried");
    }
    {
        FakeFlash fake;
        fake.disconnect_commit = true;
        throws([&] { msu2app::execute_flash(fake, plan, success_options(false)); }, "USB disconnect");
        check(fake.writes.size() == 2, "transport exceptions propagate without retries");
    }
    {
        FakeFlash fake;
        fake.wrong_read_address = true;
        auto options = success_options(); options.io_timeout = expected_timeout;
        throws([&] { msu2app::execute_flash(fake, plan, options); }, "Flash read");
        check(fake.writes.size() == 1 && fake.memory[0] == 0xAA,
              "incompatible read response must fail before destructive erase");
    }
    {
        FakeFlash fake;
        fake.corrupt_reads_after_commit = true;
        throws([&] { msu2app::execute_flash(fake, plan, success_options()); }, "readback mismatch");
        check(fake.commits == 100, "write replies cannot hide readback mismatch");
    }
    {
        FakeFlash fake;
        const auto result = msu2app::execute_flash(fake, plan, success_options(), {}, [] { return true; });
        check(result.cancelled && !result.erase_started && fake.writes.empty(), "cancel before erase is harmless");
    }
    {
        FakeFlash fake;
        bool stop = false;
        const auto result = msu2app::execute_flash(fake, plan, success_options(false),
            [&](const msu2app::FlashProgress& p) {
                if (p.phase == msu2app::FlashPhase::writing && p.completed == 1) stop = true;
            }, [&] { return stop; });
        check(result.cancelled && result.pages_written == 1 && result.erase_completed,
              "cancellation must retain partial work accounting");
        check(fake.commits == 1 && fake.writes.size() == 2, "cancel occurs between committed pages");
    }
    {
        FakeFlash fake;
        auto options = success_options(); options.io_timeout = msu2::Milliseconds{0};
        throws([&] { msu2app::execute_flash(fake, plan, options); }, "positive");
        check(fake.writes.empty(), "invalid timing fails before I/O");
    }
}

// Test-only replay recipe: the product has no arbitrary-range restore entry point.
// Overlapping fixed-size image plans can reconstruct this 112-page fake envelope;
// this proves the host primitives in a page-exact model, not physical erase safety.
void test_backup_replay_and_full_neighbor_preservation() {
    using namespace msu2app;
    FakeFlash fake;
    for (std::size_t i = 0; i < fake.memory.size(); ++i)
        fake.memory[i] = static_cast<std::uint8_t>((i * 29 + (i / 256) * 13 + i / 65536) & 255);
    const auto original = fake.memory;
    const auto plan = plan_at(3826);
    constexpr std::uint32_t envelope_page = 3824;
    constexpr std::size_t envelope_bytes = 112 * 256;
    const auto backup = read_flash_bytes(fake, envelope_page * 256, envelope_bytes, success_timeout);
    check(std::equal(backup.begin(), backup.end(), original.begin() + envelope_page * 256),
          "backup must match every original envelope byte");
    const auto result = execute_flash(fake, plan, success_options());
    check(result.pages_written == 100 && result.bytes_verified == flash_image_bytes && !result.cancelled,
          "patterned fixture must complete full write and readback");
    auto expected = original;
    std::copy(plan.rgb565.begin(), plan.rgb565.end(), expected.begin() + plan.start_page * 256);
    check(fake.memory == expected, "every byte outside the image must be preserved in page-exact fake");

    // Replay the saved bytes through real host erase/write/readback primitives,
    // never by assigning fake.memory. The second plan overlaps by 88 pages.
    for (const std::uint32_t offset : {0u, 12u}) {
        const auto begin = backup.begin() + offset * 256;
        const auto restore = make_flash_plan(std::vector<std::uint8_t>(begin, begin + flash_image_bytes),
                                             envelope_page + offset);
        const auto restored = execute_flash(fake, restore, success_options());
        check(restored.pages_written == 100 && restored.bytes_verified == flash_image_bytes && !restored.cancelled,
              "each fake backup replay window must be fully verified");
    }
    check(read_flash_bytes(fake, envelope_page * 256, envelope_bytes, success_timeout) == backup,
          "full restored envelope readback must match saved backup");
    check(fake.memory == original, "fake backup replay must restore the entire original memory");
    std::cout << "Flash fake backup replay and full-memory neighbor preservation passed (test-only recipe)\n";
}

void test_cancelled_memory_boundaries() {
    using namespace msu2app;
    const auto plan = plan_at(3826);
    for (const unsigned committed_pages : {0u, 1u, 50u, 100u}) {
        FakeFlash fake;
        const auto original = fake.memory;
        bool stop = false;
        const auto result = execute_flash(fake, plan, success_options(),
            [&](const FlashProgress& p) {
                // Erasing callback precedes the command; cancellation is observed
                // after its reply, so zero commits still leaves erased bytes.
                if ((committed_pages == 0 && p.phase == FlashPhase::erasing) ||
                    (p.phase == FlashPhase::writing && p.completed == committed_pages)) stop = true;
            }, [&] { return stop; });
        check(result.cancelled && result.erase_completed && result.pages_written == committed_pages &&
              result.bytes_verified == 0 && fake.commits == committed_pages,
              "cancel must account for exactly the committed pages without verification");
        auto expected = original;
        std::fill_n(expected.begin() + plan.start_page * 256, flash_image_bytes, 0xFF);
        std::copy_n(plan.rgb565.begin(), committed_pages * 256, expected.begin() + plan.start_page * 256);
        check(fake.memory == expected, "cancel retains partial writes and erased remainder, preserving all neighbors");
        const auto commands_after_cancel = fake.writes.size();
        check(commands_after_cancel == 3 + committed_pages,
              "cancel must send only two probes, erase, and completed commits");
    }
    std::cout << "Flash cancellation memory boundaries passed (0, 1, 50, 100 committed pages; fake only)\n";
}

void test_cancel_during_readback() {
    using namespace msu2app;
    constexpr std::size_t page_bytes = 256;
    FakeFlash fake;
    const auto plan = plan_at(3826);
    const auto first_byte = plan.start_page * page_bytes;
    std::vector<FlashPhase> phases;
    std::vector<std::size_t> verify_progress;
    bool stop = false;
    std::size_t writes_at_cancel = 0, reads_at_cancel = 0;
    const auto result = execute_flash(fake, plan, success_options(),
        [&](const FlashProgress& progress) {
            phases.push_back(progress.phase);
            if (progress.phase != FlashPhase::verifying) return;
            verify_progress.push_back(progress.completed);
            if (progress.completed == page_bytes) {
                check(fake.commits == flash_image_pages, "readback began before all page commits");
                writes_at_cancel = fake.writes.size();
                reads_at_cancel = fake.read_calls;
                stop = true;
            }
        }, [&] { return stop; });

    check(result.cancelled && result.erase_started && result.erase_completed &&
          result.pages_written == flash_image_pages && result.bytes_verified == page_bytes,
          "readback cancellation must retain 100 committed pages and 256 verified bytes");
    check(!phases.empty() && phases.back() == FlashPhase::cancelled &&
          std::find(phases.begin(), phases.end(), FlashPhase::complete) == phases.end(),
          "partial readback must finish as cancelled without a complete event");
    check(verify_progress == std::vector<std::size_t>{0, page_bytes}, "readback progress passed first page");
    check(fake.writes.size() == writes_at_cancel && fake.read_calls == reads_at_cancel,
          "transport read or write continued after cancellation");

    const auto matches_command = [&](std::size_t index, const msu2::Command& command) {
        const auto& packet = fake.writes.at(index);
        return std::equal(packet.begin(), packet.end(), command.begin(), command.end());
    };
    constexpr std::size_t first_commit = 3; // two read probes, then erase
    constexpr auto first_readback = first_commit + flash_image_pages;
    check(fake.commits == flash_image_pages && fake.writes.size() == first_readback + page_bytes,
          "expected two probes, one erase, 100 commits and one page of readback");
    check(matches_command(0, flash_read_command(first_byte)) &&
          matches_command(1, flash_read_command(first_byte + plan.rgb565.size() - 1)) &&
          matches_command(2, flash_erase_command(plan.start_page, plan.page_count())),
          "readback preflight probes must precede erase");
    for (std::uint32_t page = 0; page < flash_image_pages; ++page) {
        check(fake.writes[first_commit + page] == flash_page_packet(plan, page),
              "expected one commit per page in order before readback");
    }
    for (std::size_t byte = 0; byte < page_bytes; ++byte) {
        check(matches_command(first_readback + byte, flash_read_command(first_byte + byte)),
              "readback must request only the first page in address order");
    }
    check(std::equal(plan.rgb565.begin(), plan.rgb565.end(), fake.memory.begin() + first_byte),
          "fake memory must contain all committed bytes despite partial verification");
    std::cout << "Flash readback cancellation passed (fake transport, 100 committed, 256 verified)\n";
}
} // namespace

int main() {
    try {
        test_encoding_and_validation();
        test_roundtrip_and_display();
        test_erase_granularity();
        test_failure_and_cancellation();
        test_cancel_during_readback();
        test_backup_replay_and_full_neighbor_preservation();
        test_cancelled_memory_boundaries();
        std::cout << "Flash offline tests passed (fake transport; no hardware opened)\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
