package io.gpui.c;

import java.util.Arrays;

/** A connection owns the length of its provisional suffix, never the text. */
abstract class ImeTail {
    private int marked;

    abstract boolean apply(int erase, char[] units);

    final boolean write(CharSequence text, boolean provisional) {
        if (text == null || text.length() > 127) return false;
        char[] units = new char[text.length()];
        try {
            for (int i = 0; i < units.length; ++i) units[i] = text.charAt(i);
            if (!apply(marked, units)) return false;
            marked = provisional ? units.length : 0;
            return true;
        } finally {
            Arrays.fill(units, (char)0);
        }
    }

    final boolean delete(int before) {
        if (before < 0 || before > 127 || !apply(before, new char[0])) return false;
        marked = Math.max(0, marked - before);
        return true;
    }

    final void finish() { marked = 0; }
}
