package io.github.gohoski.notpipe;
import java.util.Locale;
public class Utils {
    public static String cleanHtml(String s) {
        return s == null ? "" : s.replaceAll("<[^>]+>", "");
    }
    public static String stripEmoji(String text) {
        return text == null ? "" : text.replaceAll("[\\x00-\\x1f]", " ").trim();
    }
    public static String formatDuration(int seconds) {
        if (seconds < 1)
            return "LIVE";
        return String.format(Locale.US, "%d:%02d", seconds / 60, seconds % 60);
    }
    public static String parseUrl(String base, String path) {
        if (path == null)
            return "";
        if (path.startsWith("//"))
            path = "https:" + path;
        if (path.startsWith("http://") || path.startsWith("https://")) {
            int slash = path.indexOf('/', path.indexOf("://") + 3);
            return slash < 0 ? base : base + path.substring(slash);
        }
        return path.startsWith("/") ? base + path : path;
    }
    public static String getHypePlaylist() { return "OLXuPDPDe3URMWBdmS4_jxdqVF08DAlAXWQ"; }
    public static long parseTextCount(String value) {
        try {
            return Long.parseLong(value.replaceAll("[^0-9]", ""));
        } catch (RuntimeException e) {
            return -1;
        }
    }
    public static boolean isYouTubeBlockingError(String value) {
        return value != null && value.toLowerCase(Locale.US).contains("blocked");
    }
}
