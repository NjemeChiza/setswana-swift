# Whisper Small e3 · Setswana-only adaptation

[Model catalogue](../MODELS.md) / [Research history](../RESEARCH.md)

**Use case.** Transcribe Setswana phrases locally with whisper.cpp. A separate machine translation model can turn the resulting text into English. The suffix e3 identifies the third training epoch.

| Item | Identifier or setting |
| --- | --- |
| Student | `openai/whisper-small`, revision `973afd24965f72e36ca33b3055d56a652f456b4d` |
| Teacher | `dsfsi-anv/whisper-large-v3-turbo-anv-tsn` |
| Speech corpus | `dsfsi-anv/za-african-next-voices`, Setswana, revision `9e95988ca3349524dfdf6c16a5b94a085001f591` |
| Training | 50.15 hours, 229 recording IDs, human transcripts plus teacher distillation |
| Export | Q8_0, 264,464,624 bytes, [SHA-256](../MODELS.md#export-fingerprints) |

## Evaluation

The native Q8 export made **1,575 word edits across 9,492 reference words (16.59% WER)** on 328 clips. Character error rate was 7.21% (2,789 edits in 38,709 characters). The recorded model hash matches the Setswana binary inside the Android 2.0.22 package. This identifies the tested weights even when the app offers other recognizers.

The phone pipeline detects speech and decodes phrases. The fixed English routing token follows the training convention and produces Setswana text. Replications should report that setting, decoding parameters and phrase boundaries. The 328-clip result does not estimate performance on live, code-switched meetings.

For the effect of using e3 transcripts as translation inputs, see [translation results](../EVALUATION.md#translation). For continued bilingual training, see [Joint 50h](joint-50h.md).
