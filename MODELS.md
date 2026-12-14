# Model catalogue

The names below distinguish project training runs from upstream models. A verified export means its embedded weight bytes matched the local manifest on 14 December 2026. This check does not establish permission to redistribute it.

| Model | Contribution | Current use |
| --- | --- | --- |
| [DSFSI Whisper Large v3 Turbo for Galaxy S26 Ultra](cards/s26-npu.md) | Device-specific conversion, compiled Qualcomm QNN graphs, cached decoding and caption integration | [S26 NPU release assets](https://github.com/NjemeChiza/setswana-swift/releases) |
| [Whisper Small Joint 50h](cards/joint-50h.md) | Continued bilingual training with adapters and full weight updates | First candidate for a model release |
| Whisper Small 5h | Distillation on 1,220 clips, 5.003 hours and 50 recorder IDs | Low-resource comparison |
| Whisper Small e3 | Setswana adaptation from OpenAI Whisper Small with a DSFSI teacher, 229 recording IDs | Earlier Q8 recognizer present in the 2.0.22 APK |
| Compact HuBERT/CTC | On-device recognition and depth experiments | Live speed baseline |
| TswanaFlow FastConformer | Bilingual CTC and RNN-T experiments | Research control for streaming and numeric errors |
| Zipformer | Bilingual pilot | Larger trial deferred |
| Joint with synthetic speech | Matched continuation with OmniVoice-generated audio | Noncommercial experiment, held back |

## Upstream components

DSFSI Whisper Large v3 Turbo served as a Setswana teacher and quality comparator. Whisper Base English is a packaged English option. NLLB-200 Distilled 600M and AfriSLM 0.8B Q4 were compared for translation. OmniVoice supplied synthetic speech. Credit each upstream project separately when describing a combined system.

## Export fingerprints

For Large, the [six-file manifest](s26-manifest.json) lists the encoder, decoder, frontend, alignment and two supporting files. The [S26 model card](cards/s26-npu.md) identifies the complete archive. The following table covers the other models.

These SHA-256 values identify extracted weights, not entire packages. Each Small payload is 264,464,624 bytes. Base English is 147,964,211 bytes.

| Local container | SHA-256 |
| --- | --- |
| whisper-small-joint-50h.swiftmodel | `1de8fb60c204cfa5d792b87d6275726aaacf9aa28858c91f21862faf9bb54ae4` |
| whisper-small-5h-comparison.swiftmodel | `8050b8a917d4c0a38b85896c2536c12e406c03da6826f320a04b4e58c7bad993` |
| Setswana Swift 2.0.22 arm64 APK, assets/models/asr/setswana.bin | `dc46bbe889d4a5d6268c7defa139fea783019af249792d7979c0ef27f701fbe5` |
| whisper-base-en.swiftmodel | `a03779c86df3323075f5e796cb2ce5029f00ec8869eee3fdfb897afe36c6d002` |

## Before distributing additional weights

Trace each export to its training checkpoint and upstream revisions. Check terms for the model, teachers, datasets, synthetic voices and bundled dependencies separately. Reproduce loading and inference on a clean device. Include a model card, tested usage instructions, versioned checksums and required notices with each eligible release. No license has been selected for this snapshot.
