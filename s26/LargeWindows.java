package org.setswana.meeting;

/** A fixed 16 kHz ring with nonoverlapping caption ownership and past-only context. */
final class LargeWindows {
    static final int HISTORY = 128000, MAX = 128000, FRAME = 512, PRE = 1536, QUIET = 6400;
    interface Sink { void accept(long start, float[] samples, int history, int length) throws Exception; }
    private final Sink sink;
    private final float[] ring = new float[HISTORY + MAX];
    private long position, lastEnd, begin = -1;
    private int quiet;

    LargeWindows(Sink sink) { this.sink = sink; }

    void append(float[] samples, int count, boolean voice) throws Exception {
        if (count <= 0 || count > FRAME || count > samples.length) throw new IllegalArgumentException("Bad frame");
        if (voice && begin < 0) begin = Math.max(lastEnd, position - PRE);
        int index = (int)(position % ring.length);
        int head = Math.min(count, ring.length - index);
        System.arraycopy(samples, 0, ring, index, head);
        System.arraycopy(samples, head, ring, 0, count - head);
        position += count;
        if (begin < 0) return;
        quiet = voice ? 0 : quiet + count;
        if (quiet >= QUIET || position - begin + FRAME > MAX) flush();
    }

    void flush() throws Exception {
        if (begin < 0) return;
        int history = (int)Math.min(begin, HISTORY);
        int length = (int)(position - begin);
        float[] window = new float[history + length];
        int index = (int)((begin - history) % ring.length);
        int head = Math.min(window.length, ring.length - index);
        System.arraycopy(ring, index, window, 0, head);
        System.arraycopy(ring, 0, window, head, window.length - head);
        // Pad only a sub-frame recording at the beginning of a stream.
        if (window.length < 320) window = java.util.Arrays.copyOf(window, 320);
        sink.accept(begin, window, history, length);
        lastEnd = position;
        begin = -1;
        quiet = 0;
    }
}
