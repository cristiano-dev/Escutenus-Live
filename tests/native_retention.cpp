#include "diar_pipeline.h"
#include <iostream>
#include <limits>

// The shortened native compaction horizon makes the two sides of upstream #70
// observable with the real model, without depending on a human speaker timeline.
int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    using namespace nemo_speech::asr;
    ggml_runtime::Params cpu;
    cpu.use_gpu = false;
    cpu.n_threads = 2;
    ggml_runtime::BackendManager backend(cpu);
    BatchingConfig batching;
    batching.enabled = false;
    DiarModel model(backend, argv[1], batching);
    DiarStream stream(model, DiarGeometry{});
    stream.set_compaction(400, 200);
    stream.hold_frames_from(0);
    std::vector<float> silence(16000);
    for (int i = 0; i < 12; ++i)
        stream.feed_audio(silence.data(), silence.size());
    auto frames = stream.n_frames();
    if (frames <= 400 || stream.frame_probs_base() != 0) {
        std::cerr << "Perda de frames ainda necessários à atribuição\n";
        return 1;
    }
    stream.hold_frames_from(std::numeric_limits<int64_t>::max());
    for (int i = 0; i < 6; ++i)
        stream.feed_audio(silence.data(), silence.size());
    stream.finish();
    std::cout << "Frames retidos para atribuição: " << frames
              << "; início retido após liberação: " << stream.frame_probs_base() << '\n';
    return stream.frame_probs_base() > 0 ? 0 : 1;
}
