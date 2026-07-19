#pragma once
/**
 * @file stream_validator.hpp
 * @brief STEP 6 — Stream Validation module.
 * Validasi response dari sidecar dan dari HTTPS stream sebelum
 * data diteruskan ke FFmpeg:
 *   - HTTP status code (200/206 only)
 *   - Content-Type (audio/*, video/*)
 *   - Content-Length > 0 dan wajar
 *   - Magic number peek (beberapa byte pertama)
 */

#include <string>
#include <vector>
#include <optional>
#include <cstdint>
#include <cstddef>

namespace dpp_yt {

/// Validation result
struct ValidationResult {
    bool valid = false;
    std::string reason;

    static ValidationResult ok() { return {true, ""}; }
    static ValidationResult fail(const std::string& reason) { return {false, reason}; }
};

/// Validate HTTP status code
inline ValidationResult validate_status_code(long status) {
    if (status == 200 || status == 206) {
        return ValidationResult::ok();
    }
    return ValidationResult::fail(
        "Invalid HTTP status: " + std::to_string(status) +
        " (expected 200 or 206)");
}

/// Validate Content-Type header
inline ValidationResult validate_content_type(const std::string& content_type) {
    if (content_type.empty()) {
        // Beberapa CDN tidak mengirim Content-Type — izinkan dengan warning
        return ValidationResult::ok();
    }

    // Allowed prefixes
    static const std::vector<std::string> allowed = {
        "audio/",
        "video/",
        "application/octet-stream",
        "binary/octet-stream"
    };

    for (const auto& prefix : allowed) {
        if (content_type.find(prefix) != std::string::npos) {
            return ValidationResult::ok();
        }
    }

    return ValidationResult::fail(
        "Invalid Content-Type: " + content_type +
        " (expected audio/* or video/*)");
}

/// Validate Content-Length
inline ValidationResult validate_content_length(int64_t content_length) {
    if (content_length == -1) {
        // Chunked transfer — tidak ada Content-Length, itu OK
        return ValidationResult::ok();
    }
    if (content_length <= 0) {
        return ValidationResult::fail("Content-Length is zero or negative");
    }
    // Sanity check: audio file biasanya > 10KB dan < 500MB
    if (content_length < 10 * 1024) {
        return ValidationResult::fail(
            "Content-Length too small (" + std::to_string(content_length) +
            " bytes) — kemungkinan bukan audio file");
    }
    if (content_length > 500LL * 1024 * 1024) {
        return ValidationResult::fail(
            "Content-Length too large (" + std::to_string(content_length / (1024*1024)) +
            " MB) — melebihi batas wajar untuk audio stream");
    }
    return ValidationResult::ok();
}

/// Validate magic bytes (file signature)
/// Harus dipanggil setelah menerima minimal 12 byte pertama
inline ValidationResult validate_magic_bytes(const uint8_t* data, size_t size) {
    if (size < 4) {
        return ValidationResult::fail("Not enough data to validate magic bytes");
    }

    // WebM (Matroska container): 0x1A 0x45 0xDF 0xA3
    if (data[0] == 0x1A && data[1] == 0x45 && data[2] == 0xDF && data[3] == 0xA3) {
        return ValidationResult::ok();
    }

    // MP4/M4A (ISO Base Media): "ftyp" at offset 4
    if (size >= 8 && data[4] == 'f' && data[5] == 't' && data[6] == 'y' && data[7] == 'p') {
        return ValidationResult::ok();
    }

    // Ogg container: "OggS"
    if (data[0] == 'O' && data[1] == 'g' && data[2] == 'g' && data[3] == 'S') {
        return ValidationResult::ok();
    }

    // FLAC: "fLaC"
    if (data[0] == 'f' && data[1] == 'L' && data[2] == 'a' && data[3] == 'C') {
        return ValidationResult::ok();
    }

    // MP3 frame sync: 0xFF followed by 0xE0+ (frame header)
    if (data[0] == 0xFF && (data[1] & 0xE0) == 0xE0) {
        return ValidationResult::ok();
    }

    // ID3v2 tag (MP3 with metadata): "ID3"
    if (size >= 3 && data[0] == 'I' && data[1] == 'D' && data[2] == '3') {
        return ValidationResult::ok();
    }

    // WAV/RIFF: "RIFF"
    if (data[0] == 'R' && data[1] == 'I' && data[2] == 'F' && data[3] == 'F') {
        return ValidationResult::ok();
    }

    // AAC ADTS frame: 0xFFF (12 bits sync word)
    if (data[0] == 0xFF && (data[1] & 0xF0) == 0xF0) {
        return ValidationResult::ok();
    }

    return ValidationResult::fail(
        "Unrecognized magic bytes — data mungkin bukan audio/video format yang valid");
}

/// Validate sidecar response URL
inline ValidationResult validate_stream_url(const std::string& url) {
    if (url.empty()) {
        return ValidationResult::fail("Stream URL is empty");
    }
    if (url.rfind("https://", 0) != 0 && url.rfind("http://", 0) != 0) {
        return ValidationResult::fail("Stream URL must start with http:// or https://");
    }
    // YouTube audio URLs biasanya dari googlevideo.com
    // Tapi jangan terlalu strict — bisa juga dari CDN lain
    if (url.length() < 30) {
        return ValidationResult::fail("Stream URL suspiciously short");
    }
    return ValidationResult::ok();
}

/// Full validation pipeline untuk response dari sidecar
struct SidecarValidation {
    ValidationResult url_check;
    // Tambahan validasi bisa ditambah di sini

    bool all_passed() const {
        return url_check.valid;
    }

    std::string first_failure() const {
        if (!url_check.valid) return url_check.reason;
        return "";
    }
};

inline SidecarValidation validate_sidecar_response(const std::string& url,
                                                    const std::string& title,
                                                    double duration) {
    SidecarValidation result;
    result.url_check = validate_stream_url(url);
    return result;
}

/// Full validation pipeline untuk HTTP stream response
struct StreamValidation {
    ValidationResult status_check;
    ValidationResult content_type_check;
    ValidationResult content_length_check;

    bool all_passed() const {
        return status_check.valid &&
               content_type_check.valid &&
               content_length_check.valid;
    }

    std::string first_failure() const {
        if (!status_check.valid) return status_check.reason;
        if (!content_type_check.valid) return content_type_check.reason;
        if (!content_length_check.valid) return content_length_check.reason;
        return "";
    }
};

inline StreamValidation validate_stream_response(long status,
                                                  const std::string& content_type,
                                                  int64_t content_length) {
    StreamValidation result;
    result.status_check = validate_status_code(status);
    result.content_type_check = validate_content_type(content_type);
    result.content_length_check = validate_content_length(content_length);
    return result;
}

} // namespace dpp_yt