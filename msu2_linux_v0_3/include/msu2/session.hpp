#pragma once
#include "msu2/protocol.hpp"
#include "msu2/trace.hpp"
#include "msu2/transport.hpp"
#include <functional>
#include <stdexcept>
#include <string>
#include <thread>
namespace msu2 {
// Orientation only. Window replies are always exact.
enum class AckMode { prefix, echo };
struct ReplyTimeout : std::runtime_error {using std::runtime_error::runtime_error;};
struct UnexpectedReply : std::runtime_error {using std::runtime_error::runtime_error;};
// Raised only while waiting for the version broadcast: nothing was sent.
struct HandshakeCancelled : std::runtime_error {using std::runtime_error::runtime_error;};
// How a display payload is divided into write calls. The bytes and their order
// are the same in both modes.
//   fixed   every write is write_chunk bytes, the last one may be shorter
//   spread  plan_payload_writes(); write_chunk is not used
enum class WriteSplit { fixed, spread };
// Write lengths for a display payload, 6..60 B each and all multiples of 6.
// Consecutive writes (the next 18 B window included) whose total is a multiple
// of the 64 B USB packet are kept as long as practical: at least 16 writes for
// every length up to a full frame, against 4 for plain 60 B writes. This only
// lowers the chance that the host driver ends a transfer on such a multiple;
// the driver decides how writes are merged.
std::vector<std::uint8_t> plan_payload_writes(std::size_t payload_bytes);
// An unconnected device broadcasts its version about every 100 ms (95.7..120.1
// ms over 1344 recorded gaps). It appears to drop the handshake echo if a
// broadcast is still being sent, so the handshake is sent right after a new
// broadcast, never because of one that was already queued.
// A broadcast is new when the input was seen empty for handshake_quiet before
// its first byte. Queued ones arrived within 0.11 ms of opening.
inline constexpr Milliseconds handshake_quiet{20};
// Longest wait for a new broadcast after the first complete one. Then the
// handshake is sent anyway, as older versions did at once. It is cut short to
// leave handshake_quiet before the handshake_timeout deadline.
inline constexpr Milliseconds handshake_fresh_wait{300};
// The last handshake() call, also valid after it failed. For logs only.
struct HandshakeTiming {
    bool sent=false;
    bool fresh=false;              // sent after a new broadcast, not after the longest wait
    unsigned banners_before=0;     // complete broadcasts read before sending
    unsigned banners_during_echo=0;// complete broadcasts read between sending and the echo
    std::int64_t wait_us=0;        // from the start until sending, or until the failure
    std::int64_t echo_us=-1;       // from sending until the echo, or until the failure
};
struct SessionOptions {
    Milliseconds handshake_timeout{5000}; // for the version broadcast
    // Checked at least every 50 ms until the handshake is sent, not after that.
    std::function<bool()> handshake_cancelled;
    Milliseconds io_timeout{2000};
    std::size_t write_chunk=3840; // Core default; must be a multiple of 6. Used by WriteSplit::fixed.
    WriteSplit write_split=WriteSplit::fixed; // The macOS App selects spread.
    AckMode ack_mode=AckMode::prefix;
    // Optional, owned by the caller and must outlive the Session. Tracing only
    // observes: the transport call sequence, arguments and timeouts are the
    // same with or without it.
    TraceSink* trace=nullptr;
    bool trace_chunks=false; // also record every payload write call
};
struct TransferStats {
    double window_ack_ms=0;
    double payload_write_ms=0;
    std::size_t bytes=0;
    std::size_t write_calls=0;
};
// Not thread-safe: create and use on one thread. I/O methods enforce the
// construction thread; observers and trace-context setters need the same ownership.
class Session {
public:
    explicit Session(Transport&, SessionOptions = {});
    // Wait for a new 00 MSN + two ASCII digits, send MSNCN once, then require its exact echo.
    int handshake();
    const HandshakeTiming& handshake_timing() const { return handshake_timing_; }
    void set_orientation(unsigned value);
    TransferStats send(const EncodedFrame& frame);
    const std::vector<std::uint8_t>& last_response() const { return last_response_; }
    bool connected() const { return connected_; }
    // Diagnostic labels for following events only; no effect on I/O.
    void set_trace_context(std::int64_t frame, int patch) { trace_frame_=frame; trace_patch_=patch; }
private:
    void require_owner() const;
    void wait_pattern(const std::vector<std::uint8_t>& pattern, Milliseconds timeout, const char* stage);
    enum class Reply { banner, echo, window };
    int wait_control(Reply, std::chrono::steady_clock::time_point deadline, const char* stage);
    void check_input(const char* stage);
    void trace_guard(const char* stage,const char* result,const std::uint8_t*,std::size_t) const;
    std::string rx_evidence(const char* stage,const std::uint8_t*,std::size_t) const;
    void await_lcd(const Command& cmd, const char* stage);
    void drain_orientation_tail(const char* stage);
    TraceEvent trace_event(const char* kind, const char* stage, const char* result) const;
    void trace_tx(const char* stage, std::size_t length, std::int64_t write_us,
                  std::size_t offset=0, std::size_t index=0) const;
    void trace_failure(const char* stage, std::size_t done, std::int64_t elapsed_us) const;
    Transport& transport_;
    SessionOptions options_;
    std::thread::id owner_;
    bool connected_=false;
    HandshakeTiming handshake_timing_;
    std::vector<std::uint8_t> last_response_;
    std::int64_t trace_frame_=-1;
    int trace_patch_=-1;
};
}
