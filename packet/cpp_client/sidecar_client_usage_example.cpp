// Contoh pemakaian di command handler /play milik bot DPP Anda.
// Ini skeleton -- sesuaikan dengan struktur command handler & voice streaming
// (Boost.Beast, STEP 5) yang sudah Anda punya.
#include "sidecar_client.hpp"
#include <iostream>

void handle_play_command(/* dpp::slashcommand_t event, */ const std::string& video_id) {
    static dpp_yt::SidecarClient sidecar; // 127.0.0.1:8787, atau sesuaikan config

    auto result = sidecar.fetch_stream(video_id);

    switch (result.status) {
        case dpp_yt::FetchStatus::Ok: {
            const auto& info = *result.info;
            std::cout << "Streaming: " << info.title
                      << " (cached=" << info.cached << ")\n";
            // -> lanjut ke STEP 5: buka koneksi Boost.Beast ke info.url,
            //    pipe ke FFmpeg -> DPP voice, seperti pipeline lama.
            break;
        }
        case dpp_yt::FetchStatus::TemporarilyUnavailable: {
            // event.reply("It take few moments. Please wait...");
            std::cout << "Bot reply: It take few moments. Please wait...\n";
            // Opsional: jadwalkan auto-retry sekali lagi setelah beberapa detik,
            // alih-alih user harus ketik ulang command.
            break;
        }
        case dpp_yt::FetchStatus::Failed: {
            std::cout << "Gagal ambil stream: " << result.error_message << "\n";
            // event.reply("Maaf, lagu tidak bisa diputar saat ini.");
            break;
        }
    }
}
