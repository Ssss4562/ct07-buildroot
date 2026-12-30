package io.github.gohoski.notpipe.api;
import java.io.IOException;
final class InvidiousCompanion {
    // Let the media helper handle the download. Never probe outside the selected instance.
    static String resolvePlayableUrl(String url, String context) throws IOException {
        if (url == null || !url.startsWith("https://") || url.indexOf('\n') >= 0 ||
            url.indexOf('\r') >= 0 || url.length() > 12000)
            throw new IOException("Invalid video URL");
        return url;
    }
}
