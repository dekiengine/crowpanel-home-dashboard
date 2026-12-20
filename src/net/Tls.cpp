// A Socket's TLS, for https: on the board ESP-IDF's (esp-tls, with its bundle
// of the authorities that sign certificates), on Windows its own (SChannel,
// looked up when first used, as the sockets are). Elsewhere there is none.

#include "net/Socket.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <string>

#ifdef ESP_PLATFORM
#include "esp_crt_bundle.h"
#include "esp_tls.h"
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#define SECURITY_WIN32
#include <windows.h>
#include <schannel.h>
#include <security.h>
#endif

namespace Home
{

#ifdef ESP_PLATFORM

struct Socket::Tls
{
    esp_tls_t* tls = nullptr;
};

bool Socket::CanSecure()
{
    return true;
}

Socket Socket::ConnectSecure(const std::string& host, uint16_t port, int timeoutMs)
{
    esp_tls_t* tls = esp_tls_init();
    if (!tls)
    {
        return {};
    }
    esp_tls_cfg_t config = {};
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.timeout_ms = timeoutMs;
    int handle = -1;
    if (esp_tls_conn_new_sync(host.c_str(), static_cast<int>(host.size()), port, &config, tls) != 1 ||
        esp_tls_get_conn_sockfd(tls, &handle) != ESP_OK || handle < 0)
    {
        esp_tls_conn_destroy(tls);
        return {};
    }
    // Then a read with nothing there says so, and does not wait
    ::fcntl(handle, F_SETFL, ::fcntl(handle, F_GETFL, 0) | O_NONBLOCK);
    const int on = 1;
    ::setsockopt(handle, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
    Socket socket(static_cast<intptr_t>(handle));
    socket.m_Tls.reset(new Tls{ .tls = tls });
    return socket;
}

int Socket::TlsRead(char* data, size_t size)
{
    const ssize_t got = esp_tls_conn_read(m_Tls->tls, data, size);
    if (got > 0)
    {
        return static_cast<int>(got);
    }
    return got == ESP_TLS_ERR_SSL_WANT_READ || got == ESP_TLS_ERR_SSL_WANT_WRITE ? 0 : -1;
}

bool Socket::TlsWrite(std::string_view data, int timeoutMs)
{
    while (!data.empty())
    {
        const ssize_t sent = esp_tls_conn_write(m_Tls->tls, data.data(), data.size());
        if (sent > 0)
        {
            data.remove_prefix(static_cast<size_t>(sent));
        }
        else if (sent != ESP_TLS_ERR_SSL_WANT_WRITE && sent != ESP_TLS_ERR_SSL_WANT_READ)
        {
            return false;
        }
        else if (!WaitWritable(timeoutMs))
        {
            return false;
        }
    }
    return true;
}

void Socket::EndTls()
{
    // It closes the connection under it
    esp_tls_conn_destroy(m_Tls->tls);
    m_Tls.reset();
    m_Handle = kNone;
}

#elif defined(_WIN32)

namespace
{
const SecurityFunctionTableW* Sspi()
{
    static const SecurityFunctionTableW* s_Table = []() -> const SecurityFunctionTableW*
    {
        HMODULE library = LoadLibraryW(L"secur32.dll");
        if (!library)
        {
            return nullptr;
        }
        const auto start = reinterpret_cast<INIT_SECURITY_INTERFACE_W>(
            reinterpret_cast<void*>(GetProcAddress(library, "InitSecurityInterfaceW")));
        return start ? start() : nullptr;
    }();
    return s_Table;
}

constexpr DWORD kWants = ISC_REQ_SEQUENCE_DETECT | ISC_REQ_REPLAY_DETECT | ISC_REQ_CONFIDENTIALITY |
                         ISC_RET_EXTENDED_ERROR | ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM |
                         ISC_REQ_USE_SUPPLIED_CREDS;
constexpr size_t kChunk = 16 * 1024;
}

struct Socket::Tls
{
    CredHandle credentials{};
    CtxtHandle context{};
    bool hasCredentials = false;
    bool hasContext = false;
    std::wstring name;
    SecPkgContext_StreamSizes sizes{};
    // Come, and not yet decrypted; decrypted, and not yet read
    std::string in;
    std::string plain;
};

bool Socket::CanSecure()
{
    return Sspi() != nullptr;
}

namespace
{
// One step of the handshake with what has come in `in`, whatever is left of it
// kept there. Its token for the server, when it has one, goes to `send`.
SECURITY_STATUS Step(const SecurityFunctionTableW& sspi, CredHandle& credentials, CtxtHandle& context, bool first,
                     std::wstring& name, std::string& in, std::string& send)
{
    SecBuffer inBuffers[2] = { { static_cast<ULONG>(in.size()), SECBUFFER_TOKEN, in.data() },
                               { 0, SECBUFFER_EMPTY, nullptr } };
    SecBufferDesc inDesc{ SECBUFFER_VERSION, 2, inBuffers };
    SecBuffer outBuffers[1] = { { 0, SECBUFFER_TOKEN, nullptr } };
    SecBufferDesc outDesc{ SECBUFFER_VERSION, 1, outBuffers };
    ULONG got = 0;
    const SECURITY_STATUS status =
        sspi.InitializeSecurityContextW(&credentials, first ? nullptr : &context, name.data(), kWants, 0, 0,
                                        first ? nullptr : &inDesc, 0, first ? &context : nullptr, &outDesc, &got,
                                        nullptr);
    send.clear();
    if (outBuffers[0].pvBuffer)
    {
        send.assign(static_cast<const char*>(outBuffers[0].pvBuffer), outBuffers[0].cbBuffer);
        sspi.FreeContextBuffer(outBuffers[0].pvBuffer);
    }
    if (status != SEC_E_INCOMPLETE_MESSAGE && !first)
    {
        if (inBuffers[1].BufferType == SECBUFFER_EXTRA && inBuffers[1].cbBuffer <= in.size())
        {
            in.erase(0, in.size() - inBuffers[1].cbBuffer);
        }
        else
        {
            in.clear();
        }
    }
    return status;
}
}

Socket Socket::ConnectSecure(const std::string& host, uint16_t port, int timeoutMs)
{
    const SecurityFunctionTableW* sspi = Sspi();
    if (!sspi)
    {
        return {};
    }
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    Socket socket = Connect(host, port, timeoutMs, false);
    if (!socket.IsOpen())
    {
        return {};
    }
    socket.m_Tls.reset(new Tls());
    Tls& tls = *socket.m_Tls;
    tls.name.assign(host.begin(), host.end());
    SCHANNEL_CRED wanted{};
    wanted.dwVersion = SCHANNEL_CRED_VERSION;
    // Windows checks the certificate and its name itself
    wanted.dwFlags = SCH_CRED_AUTO_CRED_VALIDATION | SCH_CRED_NO_DEFAULT_CREDS | SCH_USE_STRONG_CRYPTO;
    if (sspi->AcquireCredentialsHandleW(nullptr, const_cast<wchar_t*>(UNISP_NAME_W), SECPKG_CRED_OUTBOUND, nullptr,
                                        &wanted, nullptr, nullptr, &tls.credentials, nullptr) != SEC_E_OK)
    {
        return {};
    }
    tls.hasCredentials = true;
    const auto readMore = [&socket, &tls, until]
    {
        char chunk[kChunk];
        while (std::chrono::steady_clock::now() < until)
        {
            const int got = socket.RawRead(chunk, sizeof(chunk));
            if (got > 0)
            {
                tls.in.append(chunk, static_cast<size_t>(got));
                return true;
            }
            if (got < 0)
            {
                return false;
            }
            socket.WaitReadable(50);
        }
        return false;
    };
    std::string send;
    bool first = true;
    while (true)
    {
        const SECURITY_STATUS status = Step(*sspi, tls.credentials, tls.context, first, tls.name, tls.in, send);
        if (first && (status == SEC_E_OK || status == SEC_I_CONTINUE_NEEDED))
        {
            tls.hasContext = true;
        }
        first = false;
        if (!send.empty() && !socket.RawWrite(send, timeoutMs))
        {
            return {};
        }
        if (status == SEC_E_OK)
        {
            break;
        }
        if (status != SEC_I_CONTINUE_NEEDED && status != SEC_E_INCOMPLETE_MESSAGE)
        {
            // Among them a certificate nobody trusts, or for another name
            return {};
        }
        // What is left over is the next step's
        if ((status == SEC_E_INCOMPLETE_MESSAGE || tls.in.empty()) && !readMore())
        {
            return {};
        }
    }
    if (sspi->QueryContextAttributesW(&tls.context, SECPKG_ATTR_STREAM_SIZES, &tls.sizes) != SEC_E_OK)
    {
        return {};
    }
    return socket;
}

int Socket::TlsRead(char* data, size_t size)
{
    const SecurityFunctionTableW& sspi = *Sspi();
    Tls& tls = *m_Tls;
    while (tls.plain.empty())
    {
        if (!tls.in.empty())
        {
            SecBuffer buffers[4] = { { static_cast<ULONG>(tls.in.size()), SECBUFFER_DATA, tls.in.data() },
                                     { 0, SECBUFFER_EMPTY, nullptr },
                                     { 0, SECBUFFER_EMPTY, nullptr },
                                     { 0, SECBUFFER_EMPTY, nullptr } };
            SecBufferDesc desc{ SECBUFFER_VERSION, 4, buffers };
            const SECURITY_STATUS status = sspi.DecryptMessage(&tls.context, &desc, 0, nullptr);
            if (status == SEC_E_OK || status == SEC_I_RENEGOTIATE)
            {
                std::string extra;
                for (const SecBuffer& buffer : buffers)
                {
                    if (buffer.BufferType == SECBUFFER_DATA)
                    {
                        tls.plain.append(static_cast<const char*>(buffer.pvBuffer), buffer.cbBuffer);
                    }
                    else if (buffer.BufferType == SECBUFFER_EXTRA)
                    {
                        extra.assign(static_cast<const char*>(buffer.pvBuffer), buffer.cbBuffer);
                    }
                }
                tls.in = std::move(extra);
                if (status == SEC_I_RENEGOTIATE)
                {
                    // TLS 1.3 says more after the handshake, such as tickets:
                    // the handshake takes it
                    std::string send;
                    const SECURITY_STATUS more =
                        Step(sspi, tls.credentials, tls.context, false, tls.name, tls.in, send);
                    if ((!send.empty() && !RawWrite(send, 2000)) ||
                        (more != SEC_E_OK && more != SEC_I_CONTINUE_NEEDED && more != SEC_E_INCOMPLETE_MESSAGE))
                    {
                        return -1;
                    }
                }
                continue;
            }
            if (status != SEC_E_INCOMPLETE_MESSAGE)
            {
                // Closed by the server (SEC_I_CONTEXT_EXPIRED), or broken
                return -1;
            }
        }
        char chunk[kChunk];
        const int got = RawRead(chunk, sizeof(chunk));
        if (got <= 0)
        {
            return got;
        }
        tls.in.append(chunk, static_cast<size_t>(got));
    }
    const size_t count = std::min(size, tls.plain.size());
    std::memcpy(data, tls.plain.data(), count);
    tls.plain.erase(0, count);
    return static_cast<int>(count);
}

bool Socket::TlsWrite(std::string_view data, int timeoutMs)
{
    const SecurityFunctionTableW& sspi = *Sspi();
    Tls& tls = *m_Tls;
    std::string packet;
    while (!data.empty())
    {
        const size_t count = std::min<size_t>(data.size(), tls.sizes.cbMaximumMessage);
        const ULONG head = tls.sizes.cbHeader;
        packet.assign(head + count + tls.sizes.cbTrailer, '\0');
        std::memcpy(packet.data() + head, data.data(), count);
        SecBuffer buffers[4] = { { head, SECBUFFER_STREAM_HEADER, packet.data() },
                                 { static_cast<ULONG>(count), SECBUFFER_DATA, packet.data() + head },
                                 { tls.sizes.cbTrailer, SECBUFFER_STREAM_TRAILER, packet.data() + head + count },
                                 { 0, SECBUFFER_EMPTY, nullptr } };
        SecBufferDesc desc{ SECBUFFER_VERSION, 4, buffers };
        if (sspi.EncryptMessage(&tls.context, 0, &desc, 0) != SEC_E_OK ||
            !RawWrite(std::string_view(packet.data(), buffers[0].cbBuffer + buffers[1].cbBuffer + buffers[2].cbBuffer),
                      timeoutMs))
        {
            return false;
        }
        data.remove_prefix(count);
    }
    return true;
}

void Socket::EndTls()
{
    if (const SecurityFunctionTableW* sspi = Sspi())
    {
        if (m_Tls->hasContext)
        {
            sspi->DeleteSecurityContext(&m_Tls->context);
        }
        if (m_Tls->hasCredentials)
        {
            sspi->FreeCredentialsHandle(&m_Tls->credentials);
        }
    }
    m_Tls.reset();
}

#else

struct Socket::Tls
{
};

bool Socket::CanSecure()
{
    return false;
}

Socket Socket::ConnectSecure(const std::string&, uint16_t, int)
{
    return {};
}

int Socket::TlsRead(char*, size_t)
{
    return -1;
}

bool Socket::TlsWrite(std::string_view, int)
{
    return false;
}

void Socket::EndTls()
{
    m_Tls.reset();
}

#endif

void Socket::TlsFree::operator()(Tls* tls) const
{
    delete tls;
}

}
