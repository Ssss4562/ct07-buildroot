"""Small, checked integration points for the pinned mtk-oss receiver."""
from pathlib import Path
import sys

source = Path(sys.argv[1])
out = Path("work/gps")

def change(text, before, after):
    assert text.count(before) == 1, before
    return text.replace(before, after)

main = (source / "mnld_main.c").read_text()
main = change(main, "int main(int argc", '#include "report.h"\nint main(int argc')
main = change(main, "signal(SIGTERM, on_signal);", """struct sigaction act = { .sa_handler = on_signal };
    sigemptyset(&act.sa_mask);
    sigaction(SIGTERM, &act, NULL);""")
main = change(main, "    pthread_join(rx, NULL);", """    pthread_kill(rx, SIGTERM);
    pthread_join(rx, NULL);""")
main = change(main, "    mnld_chip_boot_config(&st, now_ms() - t0);", """    usleep(180000);
    int download_ok = 0;
    mnld_chip_boot_config(&st, now_ms() - t0);""")
main = change(main, "        mnld_chip_download(&st, image, image_len);",
              "        download_ok = mnld_chip_download(&st, image, image_len) == 0;")
main = change(main, "    /* 05/5 subcommand 50", """    if (!download_ok || g_stop) goto shutdown;
    /* 05/5 subcommand 50""")
main = change(main, "    while (!g_stop) {", "    while (!g_stop && getppid() != 1) {")
main = change(main, "            mnld_nmea_emit(&st, now - t0);",
              "            mnld_nmea_emit(&st, now - t0);\n            ct07_report(&st);")
main = change(main, '    mnld_log(&st.cfg, "stopping");', 'shutdown:\n    mnld_log(&st.cfg, "stopping");')
main = change(main, "             st.tick_count, st.dropped);\n    return 0;",
              "             st.tick_count, st.dropped);\n    return download_ok ? 0 : 6;")
(out / "mnld_main.c").write_text(main)
chip = (source / "mnld_chip.c").read_text()
# A missing ACK means the rest of the firmware cannot be sent in sequence.
chip = change(chip, "        mnld_chip_wait(st, 0x32, seq, MNLD_ANSWER_MS);",
              """        if (mnld_chip_wait(st, 0x32, seq, MNLD_ANSWER_MS) != 0) {
            free(payload);
            return -1;
        }""")
(out / "mnld_chip.c").write_text(chip)
