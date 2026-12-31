# SymLinux · Ctyon CT07

Подписанные обновления поверх полной версии 0.4.0. Текущая версия **0.5.1**, пакет № 2.

В 0.5.1 добавлены анимации значков, выключатель в настройках экрана и поддержка выбранных значков S40 из PNG и GIF. Файлы тем можно положить на карту в F:/nth.

[Как установить и откатить](https://github.com/Ssss4562/ct07-buildroot/blob/main/ota/README.md) · [Исходный код](https://github.com/Ssss4562/ct07-buildroot/tree/3eea7b9d2f0f73df3dade9cb6ba3376978304b72)

В настройках выберите «Обновление ПО». Для первого перехода с 0.4.0 используйте ota/bootstrap из исходников на компьютере с ADB. Для установки из файла [скачайте пакет](https://raw.githubusercontent.com/Ssss4562/ct07-buildroot/ota-ct07/9398a7fe53d4e14caae3ce6fdcfd2855b3d0359222c7fc0b341a55ce08b5a99c.ota), переименуйте его в SymLinux-CT07.ota и скопируйте в E:/Downloads или корень карты памяти.

В файле latest.json указана контрольная сумма полезной нагрузки после заголовка. В SHA256SUMS приведены суммы полных файлов. В sources находятся архивы исходников htop, ncurses и fastfetch.
