package org.setswana.meeting;

import java.io.BufferedInputStream;
import java.io.ByteArrayOutputStream;
import java.io.DataInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.text.Normalizer;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.Locale;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Streaming 30 s dec38 postprocessing. One instance per ordered stream, on the
 * recognition worker. No audio, expected captions or reference text are loaded.
 */
public final class LargeAlignment {
    private static final int EOS = 50257, VOCAB = 51866, WIDTH = 1500, HEADS = 6;
    private static final int MAP_ROW_BYTES = 2 * WIDTH * HEADS;
    private static final Pattern TIMESTAMP = Pattern.compile("<\\|[0-9]+\\.[0-9]+\\|>");
    private static final Pattern WORD = Pattern.compile("[\\p{L}\\p{N}_]+");
    private static final Pattern SPACE = Pattern.compile("[\\p{Z}\\x09-\\x0d\\x1c-\\x1f\\x85]+");
    private static final Pattern PUNCT = Pattern.compile("\\p{P}+");
    private final byte[][] pieces = new byte[VOCAB][];
    private final boolean[] special = new boolean[VOCAB];
    private final HashMap<Integer, String> folds = new HashMap<>();
    private final ArrayDeque<Prior> prior = new ArrayDeque<>();
    private int lastClip = -1, lastStart = -1, lastEnd = -1;

    private static final class Prior {
        final int end;
        final String text;
        Prior(int end, String text) { this.end = end; this.text = text; }
    }

    public static final class Result {
        public final String raw, removed, dtw, commit, loopFlag, commitLoopFlag, status;
        public final int shift;
        public final int[] bounds;
        public final boolean safeToTranslate;

        private Result(boolean eos, String raw, int[] bounds, String removed,
                       String dtw, int shift, String commit) {
            this.raw = raw;
            this.bounds = bounds;
            this.removed = removed;
            this.dtw = dtw;
            this.shift = shift;
            this.commit = commit;
            loopFlag = detect(raw);
            commitLoopFlag = detect(commit);
            status = !eos ? "unresolved_cap" : commit.isEmpty() ? "empty_commit"
                     : !commitLoopFlag.equals("none") ? "committed_loop" : "ok";
            safeToTranslate = status.equals("ok");
        }
    }

    /** Load the pinned tokenizer pieces and Unicode case folding table once. */
    public LargeAlignment(File asset) throws IOException {
        try (DataInputStream in = stream(asset)) {
            if (in.readInt() != 0x41343101 || in.readInt() != VOCAB)
                throw new IOException("Unexpected alignment asset version or vocabulary");
            for (int id = 0; id < VOCAB; id++) {
                special[id] = in.readBoolean();
                pieces[id] = new byte[in.readUnsignedByte()];
                in.readFully(pieces[id]);
            }
            int n = in.readUnsignedShort();
            for (int i = 0; i < n; i++) {
                int cp = in.readInt();
                byte[] bytes = new byte[in.readUnsignedByte()];
                in.readFully(bytes);
                folds.put(cp, new String(bytes, StandardCharsets.UTF_8));
            }
            if (in.read() != -1 || folds.size() != n) throw new IOException("Invalid alignment asset");
        }
    }

    private static DataInputStream stream(File f) throws IOException {
        return new DataInputStream(new BufferedInputStream(new FileInputStream(f)));
    }

    /** Also call on cancellation or a new meeting even when the clip ID is reused. */
    public void reset() {
        prior.clear();
        lastClip = lastStart = lastEnd = -1;
    }

    public Result accept(int clip, int start, int begin, int end, int[] ids, File map)
            throws IOException {
        int bytes = expectedLength(ids);
        if (map.length() != bytes) throw new IOException("Wrong attention file length");
        byte[] data = new byte[bytes];
        try (DataInputStream in = stream(map)) {
            in.readFully(data);
            if (in.read() != -1) throw new IOException("Trailing attention data");
        }
        return accept(clip, start, begin, end, ids, data);
    }

    private static int expectedLength(int[] ids) {
        if (ids == null || ids.length < 5 || ids.length > 200 ||
                ids[0] != 50258 || ids[1] < 50259 || ids[1] > 50358 ||
                ids[2] != 50360 || ids[3] != 50364)
            throw new IllegalArgumentException("Invalid prompt or call count");
        for (int i = 4; i < ids.length; i++) {
            if (ids[i] < 0 || ids[i] >= VOCAB || (ids[i] == EOS && i != ids.length - 1))
                throw new IllegalArgumentException("Invalid decoder token or early EOS");
        }
        if (ids[ids.length - 1] != EOS && ids.length != 200)
            throw new IllegalArgumentException("Incomplete decoder result");
        return (ids.length - 4) * MAP_ROW_BYTES;
    }

    /**
     * Absolute 16 kHz samples [start, end), ownership [begin, end). The decoder
     * IDs include four prompt IDs and EOS if reached. Map is little-endian U16
     * [ids.length - 4, 6, 1500], including the boundary predicted at EOS.
     */
    public Result accept(int clip, int start, int begin, int end, int[] ids, byte[] map) {
        Result result = preview(clip, start, begin, end, ids, map);
        commit(clip, start, end, result);
        return result;
    }

    Result preview(int clip, int start, int begin, int end, int[] ids, byte[] map) {
        if (clip < 0 || start < 0 || begin < start || end <= begin ||
                begin - start > LargeWindows.HISTORY || end - start < 320 || end - start > 480000 ||
                (lastClip == clip && (start < lastStart || end <= lastEnd)))
            throw new IllegalArgumentException("Invalid or out-of-order window");
        if (map == null || map.length != expectedLength(ids))
            throw new IllegalArgumentException("Wrong attention buffer length");

        boolean eos = ids[ids.length - 1] == EOS;
        int stop = ids.length - (eos ? 1 : 0);
        String raw = strip(decode(ids, 4, stop, true));
        Result result;
        if (!eos) {
            // No final token boundary. Keep raw evidence, never emit a partial.
            result = new Result(false, raw, new int[0], "", "", 0, "");
        } else {
            int[] bounds = align(map, ids.length - 4, (end - start) / 320);
            int history = begin - start, split = 4;
            // The decoder hears the whole gap, but only part of that audio
            // belongs to a previous caption. A word spanning the new onset
            // can have its midpoint in silence, especially the first token.
            int overlap = clip == lastClip ? Math.max(0, Math.min(begin, lastEnd) - start) : 0;
            for (int i = 1; i < bounds.length; i++) {
                int twiceMiddle = bounds[i - 1] + bounds[i];
                if (twiceMiddle < 2 * history && (bounds[i] <= history || twiceMiddle < 2 * overlap)) split++;
            }
            while (split > 4 && split < stop && !decode(ids, split, split + 1, false).startsWith(" "))
                split--;
            String removed = decode(ids, 4, split, false);
            String kept = history == 0 ? raw : strip(decode(ids, split, stop, false));
            StringBuilder previous = new StringBuilder();
            if (clip == lastClip) {
                for (Prior p : prior) if (p.end > start) previous.append(' ').append(p.text);
            }
            String[] words = words(raw);
            int cut = words(removed).length;
            int shift = correction(previous.toString(), words, cut);
            String commit = shift == 0 ? kept : join(words, cut + shift, words.length);
            result = new Result(true, raw, bounds, removed, kept, shift, commit);
        }
        return result;
    }

    // A short new utterance can collapse into a single word attributed entirely
    // to the old audio. Confirm it against the new audio alone before emitting it.
    boolean needsConfirmation(int clip, int start, int begin, int end, Result primary) {
        int samples = end - begin;
        return clip == lastClip && start < lastEnd && begin >= lastEnd
            && samples >= 10240 && samples <= 32000
            && "empty_commit".equals(primary.status) && primary.raw.matches("[\\p{L}\\p{M}]+")
            && primary.raw.equals(strip(primary.removed));
    }

    static boolean confirms(Result primary, Result independent) {
        return independent.safeToTranslate && independent.commit.equals(primary.raw);
    }

    // Always advance on the original schedule, even after a shorter acoustic view.
    void commit(int clip, int start, int end, Result result) {
        if (clip == lastClip && (start < lastStart || end <= lastEnd))
            throw new IllegalStateException("Duplicate or unordered Large commit");
        if (clip != lastClip) reset();
        while (!prior.isEmpty() && prior.peekFirst().end <= start) prior.removeFirst();
        if (result.safeToTranslate) prior.addLast(new Prior(end, result.commit));
        lastClip = clip;
        lastStart = start;
        lastEnd = end;
    }

    private String decode(int[] ids, int from, int to, boolean skipSpecial) {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        for (int i = from; i < to; i++) {
            int id = ids[i];
            if (!skipSpecial || !special[id]) bytes.write(pieces[id], 0, pieces[id].length);
        }
        // Byte-level BPE can split one UTF-8 character across multiple tokens.
        String s = new String(bytes.toByteArray(), StandardCharsets.UTF_8)
                .replace(" .", ".").replace(" ?", "?").replace(" !", "!").replace(" ,", ",")
                .replace(" ' ", "'").replace(" n't", "n't").replace(" 'm", "'m")
                .replace(" 's", "'s").replace(" 've", "'ve").replace(" 're", "'re");
        return TIMESTAMP.matcher(s).replaceAll("");
    }

    private static boolean space(char c) {
        return Character.isWhitespace(c) || Character.isSpaceChar(c) || c == 0x85;
    }

    private static String strip(String s) {
        int left = 0, right = s.length();
        while (left < right && space(s.charAt(left))) left++;
        while (left < right && space(s.charAt(right - 1))) right--;
        return s.substring(left, right);
    }

    private static String[] words(String s) {
        s = strip(s);
        return s.isEmpty() ? new String[0] : SPACE.split(s);
    }

    private static String join(String[] words, int from, int to) {
        StringBuilder s = new StringBuilder();
        for (int i = from; i < to; i++) {
            if (i > from) s.append(' ');
            s.append(words[i]);
        }
        return s.toString();
    }

    private String[] normalizedWords(String s) {
        String normalized = Normalizer.normalize(s, Normalizer.Form.NFKC);
        StringBuilder folded = new StringBuilder();
        for (int i = 0; i < normalized.length();) {
            int cp = normalized.codePointAt(i);
            String replacement = folds.get(cp);
            if (replacement == null) folded.appendCodePoint(cp);
            else folded.append(replacement);
            i += Character.charCount(cp);
        }
        return words(PUNCT.matcher(folded).replaceAll(" "));
    }

    // Longest suffix match, then smallest shift, then lower boundary. Never
    // change the unnormalized words used to display or translate the caption.
    private int correction(String previous, String[] words, int cut) {
        String[] before = normalizedWords(previous);
        if (before.length < 2) return 0;
        int best = 1, shift = 0;
        for (int end = Math.max(0, cut - 2); end <= Math.min(cut + 2, words.length); end++) {
            String[] prefix = normalizedWords(join(words, 0, end));
            int k = 0;
            while (k < before.length && k < prefix.length &&
                    before[before.length - 1 - k].equals(prefix[prefix.length - 1 - k])) k++;
            if (k > best || (k == best && Math.abs(end - cut) < Math.abs(shift))) {
                best = k;
                shift = end - cut;
            }
        }
        return shift;
    }

    /** Retrospective six-copy check from dsfsi_regression.detect. */
    static String detect(String text) {
        Matcher matcher = WORD.matcher(text.toLowerCase(Locale.ROOT));
        ArrayList<String> words = new ArrayList<>();
        while (matcher.find()) {
            String word = matcher.group();
            if (word.length() >= 6) {
                int[] points = new int[word.length()];
                int end = 0;
                for (int i = 0; i < word.length();) {
                    int cp = word.codePointAt(i);
                    points[end++] = cp;
                    i += Character.charCount(cp);
                    for (int n = 1; n <= 16 && 6 * n <= end; n++) {
                        int t = end - n - 1;
                        while (t >= end - 6 * n && points[t] == points[t + n]) t--;
                        if (t < end - 6 * n) return "character";
                    }
                }
            }
            words.add(word);
            int end = words.size();
            for (int n = 1; n <= 4 && 6 * n <= end; n++) {
                int t = end - n - 1;
                while (t >= end - 6 * n && words.get(t).equals(words.get(t + n))) t--;
                if (t < end - 6 * n) return "phrase";
            }
        }
        return "none";
    }

    private static int u16(byte[] data, int i) {
        return (data[i] & 255) | ((data[i + 1] & 255) << 8);
    }

    private static float min(float a, float b) { return a < b ? a : b; }
    private static float max(float a, float b) { return a > b ? a : b; }

    // Discard the min and max of the first six values, then of the four
    // survivors. The middle of the remaining three is the median of seven.
    private static float median(float[] v, int i) {
        float a = v[i], b = v[i + 1], c = v[i + 2];
        float d = v[i + 3], e = v[i + 4], f = v[i + 5], g = v[i + 6];
        float abLo = min(a, b), abHi = max(a, b);
        float deLo = min(d, e), deHi = max(d, e);
        float x = max(min(abLo, c), min(deLo, f));
        float y = min(max(abHi, c), max(deHi, f));
        float z = max(abLo, min(abHi, c));
        float w = max(deLo, min(deHi, f));
        float p = max(min(x, y), min(z, w)), q = min(max(x, y), max(z, w));
        return max(min(p, q), min(max(p, q), g));
    }

    private static int[] align(byte[] data, int rows, int width) {
        // dec38's U16 scale is exactly 2^-16 and offset is zero. Compute in
        // quantized units so the scaling cancels. Max 196 rows. Long sums of
        // squares and their products below are exact for all legal inputs.
        float[] scores = new float[rows * width];
        int[] sum = new int[width];
        long[] square = new long[width];
        float[] mean = new float[width], std = new float[width], v = new float[width + 6];
        for (int h = 0; h < HEADS; h++) {
            Arrays.fill(sum, 0);
            Arrays.fill(square, 0);
            for (int r = 0; r < rows; r++) {
                int offset = r * MAP_ROW_BYTES + h * WIDTH * 2;
                for (int j = 0; j < width; j++) {
                    int x = u16(data, offset + j * 2);
                    sum[j] += x;
                    square[j] += (long) x * x;
                }
            }
            for (int j = 0; j < width; j++) {
                mean[j] = (float) sum[j] / rows;
                long varianceNumerator = square[j] * rows - (long) sum[j] * sum[j];
                std[j] = max((float) (Math.sqrt(varianceNumerator) / rows), 1e-9f * 65536);
            }
            for (int r = 0; r < rows; r++) {
                int offset = r * MAP_ROW_BYTES + h * WIDTH * 2;
                for (int j = 0; j < width; j++)
                    v[3 + j] = (u16(data, offset + j * 2) - mean[j]) / std[j];
                if (width > 3) {
                    for (int j = 1; j <= 3; j++) {
                        v[3 - j] = v[3 + j];
                        v[width + 2 + j] = v[width + 2 - j];
                    }
                }
                for (int j = 0; j < width; j++)
                    scores[r * width + j] += width > 3 ? median(v, j) : v[3 + j];
            }
        }
        return dtw(scores, rows, width);
    }

    private static int[] dtw(float[] scores, int rows, int width) {
        // Match the original float32 costs and strict tie behavior, including
        // ties between diagonal and up. Only two cost rows are needed.
        byte[] trace = new byte[rows * width];
        float[] above = new float[width + 1], current = new float[width + 1];
        Arrays.fill(above, Float.POSITIVE_INFINITY);
        above[0] = 0;
        for (int i = 0; i < rows; i++) {
            current[0] = Float.POSITIVE_INFINITY;
            for (int j = 0; j < width; j++) {
                float diag = above[j], up = above[j + 1], left = current[j];
                int ix = i * width + j;
                byte move = (byte) (diag < up && diag < left ? 0 : up < diag && up < left ? 1 : 2);
                trace[ix] = move;
                current[j + 1] = (move == 0 ? diag : move == 1 ? up : left) - scores[ix] / HEADS;
            }
            float[] tmp = above;
            above = current;
            current = tmp;
        }
        int[] bounds = new int[rows];
        int i = rows - 1, j = width - 1;
        while (i >= 0 && j >= 0) {
            bounds[i] = 320 * j;
            int move = trace[i * width + j];
            if (move != 2) i--;
            if (move != 1) j--;
        }
        if (i != -1 || j != -1) throw new IllegalStateException("Incomplete DTW trace");
        return bounds;
    }
}
