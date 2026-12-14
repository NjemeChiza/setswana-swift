# Setswana Swift · Setswana speech recognition and translation

Research on offline automatic speech recognition (ASR) for **Setswana (Tswana, tsn, tn)**, Setswana–English code-switching and Setswana-to-English machine translation on Android.

Swift is an Android research app with a Windows review companion. The aim is to let someone follow a meeting on a phone, hear a difficult passage again, and correct the transcript or translation. Speakers can change languages mid-sentence. The transcript should preserve that switch while the English caption conveys what the speaker meant.

**Research snapshot · 14 December 2026**

### Galaxy S26 Ultra · Setswana Whisper Large v3 Turbo

[Model download and releases](https://github.com/NjemeChiza/setswana-swift/releases) · [Installation and hardware requirements](cards/s26-npu.md) · [Reference implementation](s26/README.md) · [Checksums](s26-manifest.json)

The S26 pack runs DSFSI’s Setswana recognizer on the Qualcomm SM8850 neural processing unit (NPU). It requires a compatible Setswana Swift runtime. The download contains compiled speech models and supporting files. The Android app, Qualcomm runtime, translator, recordings and training data are separate.

The phone replay produced **15.53% word error rate** on one 525-second Botswana address with live pacing. See the [test conditions](EVALUATION.md#phone-replay) before comparing this result with saved audio or other devices.

## Find a model or experiment

| Research question | Start with |
| --- | --- |
| Can I run Whisper Large on the Galaxy S26 Ultra NPU? | [DSFSI Setswana Large v3 Turbo for Qualcomm QNN](cards/s26-npu.md) |
| How much can I learn from five hours of labelled Setswana speech? | [Whisper Small 5h distillation](cards/whisper-small-5h.md) |
| Which Setswana-only model runs through whisper.cpp? | [Whisper Small e3, 50 hours](cards/whisper-small-e3.md) |
| How was English retained during Setswana fine-tuning? | [Whisper Small Joint 50h, full fine-tuning with LoRA](cards/joint-50h.md) |
| Which streaming architectures were tested? | [Compact, TswanaFlow FastConformer and Zipformer](cards/streaming.md) |
| How much does a transcription error affect translation? | [NLLB and AfriSLM on the same 43 clips](EVALUATION.md#translation) |
| Did synthetic training speech help? | [OmniVoice and the matched human-only experiment](RESEARCH.md#synthetic-speech) |
| How can I compare a new recognizer with these results? | [Scoring example](EVALUATION.md#try-the-scorer) and [comparison checklist](EVALUATION.md#comparison-checklist) |

## Which recognizer should we use?

On one 8 minute 45 second Botswana address, Compact and Whisper Small Joint made almost the same number of live transcription errors. Compact finalized 95% of phrases within **0.59 seconds** after speech ended. Joint took **3.48 seconds** at the same percentile. When Joint could process the saved recording in longer groups, its word error rate fell from **28.74% to 20.75%**.

Compact is the live latency baseline. Joint is useful for a second pass. Large produced fewer word errors on the S26 Ultra in a separate replay. Independent meetings are still needed to see how well this holds up across speakers, overlapping voices and language switches.

| Start here | What you can learn |
| --- | --- |
| [Research history](RESEARCH.md) | Which experiments changed the design and why others stopped |
| [Model catalogue](MODELS.md) | What we trained, what we evaluated and which exports we verified |
| [Results and scoring](EVALUATION.md) | Test conditions, timing, error counts and a runnable example |
| [Joint 50h model card](cards/joint-50h.md) | Training recipe, limitations and proposed first weight release |

## What would count as progress?

The long-term target is at most 10% word error rate on independently reviewed, held-out meetings. We also measure English meaning, delay and how long a reviewer spends correcting each minute of speech. A fast transcript that changes a name, number or negation can still mislead the reader.

## Citing a result

Use [CITATION.cff](CITATION.cff) for project attribution. Link the relevant model page at the commit you used. Include the evaluation set, inference mode and metric so readers can find the exact comparison. For example, “Setswana Swift, Whisper Small e3 Q8_0, 328-clip evaluation, 1,575 edits in 9,492 words, 16.59% WER.”

## Contributing

Useful contributions include reproducible scoring tests, Android timing measurements and bilingual review of examples cleared for sharing. Include the model revision, device, decoding mode and reference version with a result. Please keep meeting recordings, identifying details and private transcripts out of issues and pull requests.

## Attribution

The [Whisper MIT notice](third-party/WHISPER-LICENSE.txt) covers the upstream Whisper component. This snapshot has no project-wide license. See the [model card](cards/s26-npu.md) for DSFSI attribution and runtime dependencies.
