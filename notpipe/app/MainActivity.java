package io.github.gohoski.notpipe.api;

import android.app.Activity;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.os.Bundle;
import android.os.SystemClock;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;

import java.io.IOException;
import java.lang.reflect.Method;
import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.List;

import io.github.gohoski.notpipe.data.VideoInfo;
import io.github.gohoski.notpipe.http.HttpClient;

// CT07 front end for notPipe's TypeType and Invidious clients. No login, preferences or background
// polling.
public final class MainActivity extends Activity {
    private Panel panel;
    @Override
    public void onCreate(Bundle b) {
        super.onCreate(b);
        panel = new Panel(this);
        setContentView(panel);
    }
    @Override
    public boolean onKeyDown(int code, KeyEvent ev) {
        return panel.key(code);
    }

    static final class Panel extends View {
        static final int SEARCH = 0, LIST = 1, WAIT = 2, PLAYER = 3;
        static final int WHITE = 0xfff8f8fc, MUTED = 0xffbcc2ce, RED = 0xffff4658,
                         DARK = 0xff151820;
        static final Metadata[] SEARCH_APIS = {new TypeType("https://typetype.1356.horse"),
                                               new TypeType("https://typetype.domik.family"),
                                               new Invidious("https://invidious.malooma.bzh")};
        static final String[] VIDEO = {"https://companion.violethair.org",
                                       "https://invid.rizzed.mom", "https://invidious.malooma.bzh"};
        static final String[] QUICK = {"Ctyon CT07", "Linux", "Космос", "Me at the zoo"};
        static final String[][] ABC = {
            {" 0", ".,?!1", "абвг2", "деёжз3", "ийкл4", "мноп5", "рсту6", "фхцч7", "шщъы8",
             "ьэюя9"},
            {" 0", ".,?!1", "abc2", "def3", "ghi4", "jkl5", "mno6", "pqrs7", "tuv8", "wxyz9"}};
        final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        String query = "", message = "";
        int selected = -1, first, mode, last = -1, cycle, state, seconds;
        long lastTap;
        boolean paused, muted, buffering;
        volatile boolean cancelled;
        List<VideoInfo> videos = new ArrayList<VideoInfo>();
        Bitmap image;
        Method redraw;
        Panel(Context context) {
            super(context);
            try {
                HttpClient.open();
                redraw = Class.forName("ct07.Entry").getMethod("redraw");
            } catch (Exception e) {
                throw new IllegalStateException(e);
            }
        }
        void refresh() {
            try {
                redraw.invoke(null);
            } catch (Exception e) {
                throw new IllegalStateException(e);
            }
        }
        void setMessage(String msg) {
            synchronized (this) { message = msg; }
            refresh();
        }
        void start(final String value, final boolean video) {
            if (value.length() == 0 || state == WAIT || state == PLAYER)
                return;
            cancelled = false;
            paused = muted = buffering = false;
            seconds = 0;
            state = WAIT;
            message = video ? "Загрузка видео…" : "Ищу видео…";
            Thread worker = new Thread(new Runnable() {
                public void run() {
                    if (video)
                        play(value);
                    else
                        search(value);
                    refresh();
                }
            }, "notPipe");
            worker.setDaemon(true);
            worker.start();
        }
        void search(String term) {
            List<VideoInfo> found = null;
            for (int i = 0; i < SEARCH_APIS.length && !cancelled; i++) {
                try {
                    setMessage("Поиск  " + (i + 1) + " / " + SEARCH_APIS.length);
                    found = SEARCH_APIS[i].search(term);
                    if (found != null && !found.isEmpty())
                        break;
                } catch (Exception e) {
                    System.err.println("Search " + e.getClass().getName());
                }
            }
            synchronized (this) {
                if (cancelled || found == null || found.isEmpty()) {
                    state = SEARCH;
                    message = cancelled       ? ""
                              : found == null ? "Сеть недоступна"
                                              : "Ничего не найдено";
                    return;
                }
                videos = found;
                selected = first = 0;
                state = LIST;
                message = "";
            }
        }
        int stream(String url) throws IOException {
            if (cancelled)
                return -3;
            HttpClient.send("V" + url + "\n");
            byte[] data = new byte[240 * 230 * 2];
            while (true) {
                int size = HttpClient.input.readInt();
                if (size == -6) {
                    synchronized (this) { buffering = true; }
                    refresh();
                    continue;
                }
                if (size <= -100) {
                    if (!cancelled)
                        setMessage("Загрузка  " + (-size - 100) + " КБ");
                    continue;
                }
                if (size <= 0)
                    return size;
                int width = size >> 16, height = size & 65535;
                if (width < 1 || width > 240 || height < 1 || height > 230)
                    throw new IOException("frame");
                int sec = HttpClient.input.readInt();
                HttpClient.input.readFully(data, 0, width * height * 2);
                if (cancelled)
                    continue;
                synchronized (this) {
                    if (image == null || image.getWidth() != width || image.getHeight() != height)
                        image = Bitmap.createBitmap(width, height, Bitmap.Config.RGB_565);
                    image.copyPixelsFromBuffer(ByteBuffer.wrap(data));
                    buffering = false;
                    state = PLAYER;
                    seconds = sec;
                }
                refresh();
            }
        }
        void play(String id) {
            int result = -1;
            if (id.matches("[a-zA-Z0-9_-]{11}")) {
                for (int i = 0; i < VIDEO.length && !cancelled; i++) {
                    try {
                        setMessage("Загрузка  " + (i + 1) + " / " + VIDEO.length);
                        String url =
                            VIDEO[i] + "/companion/latest_version?id=" + id + "&itag=18&local=true";
                        result = stream(url);
                        if (result == 0 || result == -2 || result == -3 || result == -5)
                            break;
                    } catch (Exception e) {
                        break;
                    }
                }
                if (result == -1 && !cancelled) {
                    try {
                        setMessage("Получаю поток…");
                        String url = new Invidious(VIDEO[1]).getVideoUrl(id, "360", 13000);
                        result = stream(url);
                    } catch (Exception ignored) {
                    }
                }
            }
            synchronized (this) {
                state = LIST;
                image = null;
                message = cancelled || result == 0 ? ""
                          : result == -5           ? "Поток прерван"
                          : result == -2           ? "Видео больше 32 МБ"
                                                   : "Видео недоступно";
            }
        }
        void control(String s) {
            try {
                HttpClient.send(s);
            } catch (IOException ignored) {
            }
        }
        void move(int delta) {
            if (state == SEARCH)
                selected = Math.max(-1, Math.min(QUICK.length - 1, selected + delta));
            else if (state == LIST) {
                selected = Math.max(0, Math.min(videos.size() - 1, selected + delta));
                first = Math.max(0, Math.min(first, selected));
                if (selected > first + 3)
                    first = selected - 3;
            }
        }
        void type(int digit) {
            long now = SystemClock.uptimeMillis();
            selected = -1;
            if (mode == 2) {
                if (query.length() < 42)
                    query += digit;
                return;
            }
            String letters = ABC[mode][digit];
            if (last == digit && now - lastTap < 740 && query.length() > 0) {
                cycle = (cycle + 1) % letters.length();
                query = query.substring(0, query.length() - 1);
            } else
                cycle = 0;
            if (query.length() < 42)
                query += letters.charAt(cycle);
            last = digit;
            lastTap = now;
        }
        synchronized boolean key(int code) {
            boolean ok = code == KeyEvent.KEYCODE_DPAD_CENTER || code == KeyEvent.KEYCODE_CALL ||
                         code == KeyEvent.KEYCODE_SOFT_LEFT;
            boolean back = code == KeyEvent.KEYCODE_DEL;
            if (state == WAIT || state == PLAYER) {
                if (back) {
                    cancelled = true;
                    control("!");
                    message = "Отмена…";
                } else if (state == PLAYER && ok) {
                    paused = !paused;
                    control("p");
                } else if (state == PLAYER && code == KeyEvent.KEYCODE_POUND) {
                    muted = !muted;
                    control("m");
                }
                return true;
            }
            message = "";
            if (state == SEARCH && code >= KeyEvent.KEYCODE_0 && code <= KeyEvent.KEYCODE_9) {
                type(code - KeyEvent.KEYCODE_0);
                return true;
            }
            last = -1;
            if (code == KeyEvent.KEYCODE_DPAD_UP)
                move(-1);
            else if (code == KeyEvent.KEYCODE_DPAD_DOWN)
                move(1);
            else if (state == LIST) {
                if (back) {
                    state = SEARCH;
                    selected = -1;
                } else if (ok)
                    start(videos.get(selected).id, true);
                else if (code == KeyEvent.KEYCODE_DPAD_LEFT)
                    move(-4);
                else if (code == KeyEvent.KEYCODE_DPAD_RIGHT)
                    move(4);
            } else if (ok) {
                if (selected >= 0)
                    query = QUICK[selected];
                start(query.trim(), false);
            } else if (code == KeyEvent.KEYCODE_POUND)
                mode = (mode + 1) % 3;
            else if (code == KeyEvent.KEYCODE_STAR) {
                query = "";
                selected = -1;
            } else if (back && query.length() > 0) {
                query = query.substring(0, query.length() - 1);
                selected = -1;
            }
            return true;
        }
        float x0, y0;
        @Override
        public synchronized boolean onTouchEvent(MotionEvent e) {
            int x = (int)e.getX(), y = (int)e.getY();
            if (e.getAction() == MotionEvent.ACTION_DOWN) {
                x0 = x;
                y0 = y;
            }
            if (e.getAction() != MotionEvent.ACTION_UP)
                return true;
            if (Math.abs(y - y0) > 25) {
                move(y < y0 ? 3 : -3);
                return true;
            }
            if (y >= 286)
                return key(x > 120 ? KeyEvent.KEYCODE_DEL : KeyEvent.KEYCODE_DPAD_CENTER);
            if (state == SEARCH) {
                if (y >= 107 && y < 263)
                    selected = (y - 107) / 39;
                else if (y >= 45 && y <= 88)
                    selected = -1;
                else
                    return true;
            } else if (state == LIST) {
                int pos = first + (y - 48) / 58;
                if (y < 48 || y >= 280 || pos >= videos.size())
                    return true;
                selected = pos;
            }
            return key(KeyEvent.KEYCODE_DPAD_CENTER);
        }
        void text(Canvas c, String s, int x, int y, int size, int color, int max) {
            p.setTextSize(size);
            p.setColor(color);
            if (p.measureText(s) > max)
                s = s.substring(0, p.breakText(s, true, max - p.measureText("…"), null)) + "…";
            c.drawText(s, x, y, p);
        }
        void box(Canvas c, int x, int y, int w, int h, int radius, int color) {
            p.setColor(color);
            c.drawRoundRect(x, y, x + w, y + h, radius, radius, p);
        }
        void playIcon(Canvas c, int x, int y, int color) {
            Path path = new Path();
            path.moveTo(x, y);
            path.lineTo(x + 10, y + 6);
            path.lineTo(x, y + 12);
            path.close();
            p.setColor(color);
            c.drawPath(path, p);
        }
        @Override
        protected synchronized void onDraw(Canvas c) {
            c.drawColor(DARK);
            box(c, 10, 10, 30, 22, 6, RED);
            playIcon(c, 21, 15, WHITE);
            text(c, "notPipe", 47, 29, 21, WHITE, 120);
            if (state == LIST)
                text(c, (selected + 1) + " / " + videos.size(), 169, 27, 15, MUTED, 67);
            if (state == SEARCH) {
                text(c, new String[] {"АБВ", "ABC", "123"}[mode] + "  #", 178, 27, 15, MUTED, 62);
                box(c, 9, 44, 222, 39, 9, selected < 0 ? WHITE : 0xff363945);
                String s = query;
                p.setTextSize(17);
                while (s.length() > 0 && p.measureText(s) > 198)
                    s = s.substring(1);
                text(c, s.length() == 0 ? "Поиск видео" : s, 18, 70, 17,
                     selected < 0 ? DARK : WHITE, 202);
                text(c, "Быстрый поиск", 12, 102, 13, MUTED, 210);
                for (int i = 0; i < QUICK.length; i++) {
                    int y = 107 + 39 * i;
                    if (selected == i)
                        box(c, 8, y, 224, 37, 8, 0xff3d4353);
                    playIcon(c, 18, y + 12, selected == i ? RED : MUTED);
                    text(c, QUICK[i], 40, y + 24, 17, WHITE, 185);
                }
                text(c, message.length() > 0 ? message : "*  Очистить     #  Язык", 12, 281, 14,
                     MUTED, 218);
            } else if (state == WAIT) {
                text(c, message, 19, 152, 19, WHITE, 205);
                text(c, query, 19, 182, 16, MUTED, 204);
            } else if (state == LIST) {
                for (int i = first; i < first + 4 && i < videos.size(); i++) {
                    VideoInfo v = videos.get(i);
                    int y = 48 + 58 * (i - first);
                    if (selected == i) {
                        box(c, 6, y, 228, 55, 7, 0xff353947);
                        box(c, 6, y + 5, 4, 45, 2, RED);
                    }
                    text(c, v.title, 16, y + 22, 16, WHITE, 208);
                    text(c, v.channel, 16, y + 43, 13, MUTED, 137);
                    text(c, v.duration, 162, y + 43, 13, 0xfff6babf, 66);
                }
            } else {
                text(c,
                     paused ? "Пауза"
                            : seconds / 60 + ":" + (seconds % 60 < 10 ? "0" : "") + seconds % 60,
                     172, 26, 15, WHITE, 62);
                if (image != null)
                    c.drawBitmap(image, (240 - image.getWidth()) / 2,
                                 (230 - image.getHeight()) / 2 + 40, null);
                if (buffering && !paused) {
                    box(c, 40, 134, 160, 34, 6, DARK);
                    text(c, "Буферизация…", 56, 157, 17, WHITE, 140);
                }
                if (image != null && image.getHeight() <= 180)
                    text(c, videos.get(selected).title, 10, 268, 15, WHITE, 218);
            }
            box(c, 0, 290, 240, 30, 0, 0xff252936);
            if (state == LIST && message.length() > 0)
                text(c, message, 9, 312, 15, RED, 222);
            else {
                text(c,
                     state == PLAYER ? (paused ? "Далее" : "Пауза")
                     : state == LIST ? "Смотреть"
                     : state == WAIT ? ""
                                     : "Найти",
                     9, 311, 15, WHITE, 110);
                if (state == PLAYER)
                    text(c, muted ? "# Звук" : "# Тихо", 87, 311, 14, MUTED, 62);
                text(c,
                     state == WAIT     ? "Отмена"
                     : state == SEARCH ? "Стереть"
                                       : "Назад",
                     165, 311, 15, WHITE, 73);
            }
        }
    }
}
