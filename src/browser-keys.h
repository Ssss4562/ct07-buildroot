static void webkey(char k, int ok, int delta) {
    if (k == 'r') {
        int file = web_job == WEB_FILE;
        cancelweb();
        if (file)
            return;
        if (hist > 1) {
            hist--;
            visit(history[hist - 1], 0);
        } else {
            hist = 0;
            back();
        }
        return;
    }
    if (hist) {
        if (web_job == WEB_FILE)
            return;
        if (k == 'l') {
            cancelweb();
            back();
            address();
            return;
        }
        if (k == '@') {
            web_positions[hist - 1] = web_top;
            visit(history[hist - 1], 0);
            return;
        }
        if (!nr)
            return;
        int hit = web_hit(), idx = web_image_at(sel);
        if (k == 'A' && idx >= 0) {
            web_download(web_images[idx].src);
            return;
        }
        if (k == 'S') {
            web_download(hit >= 0 ? urls[hit] : history[hist - 1]);
            return;
        }
        if (k == '0') {
            web_mouse = !web_mouse;
            web_x = 14;
            web_y = (sel - web_top) * 21 + 10;
            return;
        }
        if ((ok || k == '5') && hit >= 0) {
            if (web_large)
                web_download(urls[hit]);
            else
                visit(urls[hit], 1);
            return;
        }
        if (k == '*' || k == '#') {
            int move = k == '#' ? 10 : -10;
            if (!web_mouse) {
                sel += move;
                if (sel < 0)
                    sel = 0;
            }
            web_scroll(web_top + move);
            return;
        }
        if (web_mouse) {
            if (k == 'L' || k == 'R') {
                web_x += delta * 12;
                if (web_x < 0)
                    web_x = 0;
                if (web_x > 220)
                    web_x = 220;
            } else if (k == 'D' || k == 'U') {
                int next = web_y + delta * 21;
                if (next < 0 || next >= WEB_ROWS * 21)
                    web_scroll(web_top + delta);
                else {
                    web_y = next;
                    web_scroll(web_top);
                }
            }
            return;
        }
    }
    if (!nr)
        return;
    sel += delta * ((k == 'R' || k == 'L') ? 10 : 1);
    if (sel < 0)
        sel = 0;
    if (sel >= nr)
        sel = nr - 1;
    if (hist)
        web_scroll(sel < web_top ? sel : sel >= web_top + WEB_ROWS ? sel - WEB_ROWS + 1 : web_top);
}
