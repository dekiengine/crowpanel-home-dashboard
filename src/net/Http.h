#pragma once

// One HTTP request and its answer, over a Socket: what signing in to Home
// Assistant and the pictures it has take.

#include "net/Socket.h"

#include <atomic>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Home
{

struct HttpAnswer
{
    // 200 and so on; 0 when none came
    int status = 0;
    std::string body{};
};

// Reads an answer out of what has come. Nothing while it is not whole; with no
// length given it is whole once the other end `closed`.
std::optional<HttpAnswer> ReadAnswer(std::string_view in, bool closed);

// Sends `body`, and waits at most `timeoutMs` for the answer. `secure`: https.
HttpAnswer HttpPost(const std::string& host, uint16_t port, bool secure, const std::string& path, std::string_view type,
                    const std::string& body, int timeoutMs, const std::atomic<bool>& stop);

// Asks for `path`, showing the key `bearer`. An answer longer than `most` is
// none.
HttpAnswer HttpGet(const std::string& host, uint16_t port, bool secure, const std::string& path,
                   const std::string& bearer, size_t most, int timeoutMs, const std::atomic<bool>& stop);

// Where a file is, and the key to show there; none for a stranger.
struct HttpPlace
{
    std::string host{};
    uint16_t port = 80;
    bool secure = false;
    std::string path{};
    std::string bearer{};
};

// A large file, such as a photo: its bytes into `into`, in one piece of memory
// of its size. The answer's status; 0 when it did not come whole, 413 when it
// is longer than `most` or than there is room for.
int HttpFile(const HttpPlace& place, size_t most, std::string& into, const std::atomic<bool>& stop);

// "host", or "host:port" when it is not the one the scheme has anyway.
std::string HostHeader(const std::string& host, uint16_t port, bool secure);

// An answer read as it comes, for one that does not end: a camera's moving
// picture.
class HttpStream
{
public:
    // Asks for `path`, showing the key `bearer`, and waits at most `timeoutMs`
    // for the head of the answer. False when none came.
    bool Open(const std::string& host, uint16_t port, bool secure, const std::string& path,
              const std::string& bearer, int timeoutMs, const std::atomic<bool>& stop);
    // 200 and so on
    int Status() const { return m_Status; }
    // Its Content-Type, such as "multipart/x-mixed-replace;boundary=frame"
    const std::string& Type() const { return m_Type; }
    // How long it is, where it says so
    std::optional<size_t> Length() const { return m_Length; }
    // What has come since, added to `into`. False once the connection ended.
    bool Read(std::string& into);

private:
    Socket m_Socket;
    int m_Status = 0;
    std::string m_Type;
    std::optional<size_t> m_Length;
    // Of the body, what came with the head
    std::string m_Early;
};

// The pictures in a multipart answer, as a camera sends them one after another.
class MjpegReader
{
public:
    // `type` is the answer's Content-Type. Broken at once when it is not
    // multipart.
    explicit MjpegReader(std::string_view type);
    void Add(std::string_view bytes) { m_In.append(bytes); }
    // The newest whole picture that has come, dropping the older ones; nothing
    // while none has since this was last asked.
    std::optional<std::string> Newest();
    bool Broken() const { return m_Broken; }

private:
    // One picture out of m_In, from its start
    std::optional<std::string> Next();

    // "--frame"
    std::string m_Line;
    std::string m_In;
    bool m_Broken = false;
};

// `text` as a value in a form: everything but letters and digits as %XX.
std::string FormValue(std::string_view text);

}
