# whisper.cpp（離線語音辨識）

- 來源：https://github.com/ggml-org/whisper.cpp 標籤 v1.9.6，MIT 授權（LICENSE-whisper.cpp.txt）。
- `bin/cpu/`：本機用 VS2022 編譯的 CPU 版（`-DBUILD_SHARED_LIBS=ON -DGGML_NATIVE=OFF -DGGML_AVX2=ON`，需要 AVX2 的 CPU）。
- `bin/cuda/`、`bin/vulkan/`：GPU 版（尚未編譯，缺 CUDA Toolkit／Vulkan SDK）；放進去後 `FWhisperRecognizer` 會自動優先載入。
  編譯時加 `-DGGML_CUDA=ON` 或 `-DGGML_VULKAN=ON`，並同樣只拷貝 whisper／ggml／ggml-base／ggml-cpu／ggml-cuda（或 ggml-vulkan）的 DLL。
- 模型檔在 `Models/whisper/`（ggml-small.bin、ggml-base.bin，來源 huggingface.co/ggerganov/whisper.cpp），不進 git。
