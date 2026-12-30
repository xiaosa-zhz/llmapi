#include "curl_internal.hh"

#include <optional>

namespace {

std::optional<std::errc> mapping(::CURLcode code) noexcept {
    switch (code) {
    case CURLE_OK:
        return std::errc{};

    // URL/API usage errors.
    case CURLE_UNSUPPORTED_PROTOCOL:
        return std::errc::protocol_not_supported;
    case CURLE_FAILED_INIT:
        return std::errc::io_error;
    case CURLE_URL_MALFORMAT:
        return std::errc::invalid_argument;
    case CURLE_NOT_BUILT_IN:
        return std::errc::not_supported;
    case CURLE_BAD_FUNCTION_ARGUMENT:
    case CURLE_UNKNOWN_OPTION:
    case CURLE_SETOPT_OPTION_SYNTAX:
    case CURLE_BAD_DOWNLOAD_RESUME:
        return std::errc::invalid_argument;
    case CURLE_RECURSIVE_API_CALL:
        return std::errc::resource_deadlock_would_occur;
    case CURLE_ABORTED_BY_CALLBACK:
        return std::errc::operation_canceled;

    // Name resolution and connection establishment.
    case CURLE_COULDNT_RESOLVE_PROXY:
    case CURLE_COULDNT_RESOLVE_HOST:
    case CURLE_FTP_CANT_GET_HOST:
        return std::errc::host_unreachable;
    case CURLE_COULDNT_CONNECT:
        return std::errc::connection_refused;
    case CURLE_GOT_NOTHING:
        return std::errc::connection_reset;
    case CURLE_FTP_ACCEPT_FAILED:
        return std::errc::connection_aborted;
    case CURLE_FTP_ACCEPT_TIMEOUT:
    case CURLE_OPERATION_TIMEDOUT:
        return std::errc::timed_out;
    case CURLE_INTERFACE_FAILED:
        return std::errc::no_such_device;
    case CURLE_AGAIN:
        return std::errc::resource_unavailable_try_again;
    case CURLE_NO_CONNECTION_AVAILABLE:
        return std::errc::resource_unavailable_try_again;
    case CURLE_QUIC_CONNECT_ERROR:
        return std::errc::protocol_error;
    case CURLE_PROXY:
        return std::errc::protocol_error;

    // Protocol-level failures.
    case CURLE_WEIRD_SERVER_REPLY:
    case CURLE_FTP_WEIRD_PASS_REPLY:
    case CURLE_FTP_WEIRD_PASV_REPLY:
    case CURLE_FTP_WEIRD_227_FORMAT:
    case CURLE_FTP_COULDNT_SET_TYPE:
    case CURLE_FTP_COULDNT_USE_REST:
    case CURLE_QUOTE_ERROR:
    case CURLE_SSL_CONNECT_ERROR:
    case CURLE_USE_SSL_FAILED:
    case CURLE_SSH:
    case CURLE_SSL_ISSUER_ERROR:
    case CURLE_FTP_PRET_FAILED:
    case CURLE_RTSP_CSEQ_ERROR:
    case CURLE_RTSP_SESSION_ERROR:
    case CURLE_FTP_BAD_FILE_LIST:
    case CURLE_HTTP2:
    case CURLE_HTTP2_STREAM:
    case CURLE_HTTP3:
    case CURLE_TFTP_ILLEGAL:
    case CURLE_TFTP_UNKNOWNID:
    case CURLE_ECH_REQUIRED:
        return std::errc::protocol_error;
    case CURLE_HTTP_RETURNED_ERROR:
    case CURLE_FTP_PORT_FAILED:
    case CURLE_FTP_COULDNT_RETR_FILE:
    case CURLE_LDAP_SEARCH_FAILED:
    case CURLE_PARTIAL_FILE:
    case CURLE_WRITE_ERROR:
    case CURLE_UPLOAD_FAILED:
    case CURLE_READ_ERROR:
    case CURLE_SEND_ERROR:
    case CURLE_RECV_ERROR:
    case CURLE_SEND_FAIL_REWIND:
    case CURLE_SSL_ENGINE_INITFAILED:
    case CURLE_SSL_SHUTDOWN_FAILED:
    case CURLE_CHUNK_FAILED:
    case CURLE_UNRECOVERABLE_POLL:
        return std::errc::io_error;

    // Files, ranges and size limits.
    case CURLE_FILE_COULDNT_READ_FILE:
    case CURLE_SSL_ENGINE_NOTFOUND:
    case CURLE_SSL_CACERT_BADFILE:
    case CURLE_SSL_CRL_BADFILE:
    case CURLE_REMOTE_FILE_NOT_FOUND:
    case CURLE_TFTP_NOTFOUND:
    case CURLE_TFTP_NOSUCHUSER:
        return std::errc::no_such_file_or_directory;
    case CURLE_REMOTE_FILE_EXISTS:
        return std::errc::file_exists;
    case CURLE_REMOTE_DISK_FULL:
        return std::errc::no_space_on_device;
    case CURLE_FILESIZE_EXCEEDED:
        return std::errc::file_too_large;
    case CURLE_TOO_LARGE:
        return std::errc::value_too_large;
    case CURLE_RANGE_ERROR:
        return std::errc::result_out_of_range;

    // Permissions, authentication and TLS verification.
    case CURLE_REMOTE_ACCESS_DENIED:
    case CURLE_LOGIN_DENIED:
    case CURLE_TFTP_PERM:
    case CURLE_LDAP_CANNOT_BIND:
    case CURLE_PEER_FAILED_VERIFICATION:
    case CURLE_SSL_PINNEDPUBKEYNOTMATCH:
    case CURLE_SSL_INVALIDCERTSTATUS:
    case CURLE_SSL_CLIENTCERT:
    case CURLE_AUTH_ERROR:
        return std::errc::permission_denied;
    case CURLE_SSL_ENGINE_SETFAILED:
    case CURLE_SSL_CERTPROBLEM:
    case CURLE_SSL_CIPHER:
        return std::errc::invalid_argument;

    // Encoding and resource limits.
    case CURLE_OUT_OF_MEMORY:
        return std::errc::not_enough_memory;
    case CURLE_BAD_CONTENT_ENCODING:
        return std::errc::illegal_byte_sequence;
    case CURLE_TOO_MANY_REDIRECTS:
        return std::errc::too_many_symbolic_link_levels;

    // Unrecognized/obsolete libcurl error codes.
    default:
        return std::nullopt;
    }
}

struct curl_category_impl : std::error_category {

    const char* name() const noexcept override {
        return "curl";
    }

    std::string message(int ev) const override {
        return ::curl_easy_strerror(static_cast<CURLcode>(ev));
    }

    std::error_condition default_error_condition(int ev) const noexcept override {
        return mapping(static_cast<CURLcode>(ev))
            .transform([](std::errc value) { return std::make_error_condition(value); })
            .value_or({ ev, *this });
    }
};

}

namespace llmapi::net {

const std::error_category& curl_category() noexcept {
    static curl_category_impl instance;
    return instance;
}

} // namespace llmapi::net
