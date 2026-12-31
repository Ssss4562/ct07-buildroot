# SymLinux · Ctyon CT07

Linux для кнопочного Ctyon CT07 с экраном 240×320 и двумя SIM. Оболочка управляется физическими клавишами. В системе работают звонки и SMS, обе камеры, Wi-Fi, Bluetooth, FM-радио, плеер и приложения Java ME. В основе Buildroot, musl и ядро MediaTek 3.18.140 для AArch64.

**[Скачать SymLinux 0.5.2](https://github.com/Ssss4562/ct07-buildroot/releases/tag/v0.5.2)** · [Что изменилось](release/install/NOTES-0.5.2.md) · [Руководство](docs/guide.md) · [История версий и Test 4.1](docs/history.md)

| Домашний экран | Меню в стиле Series 40 | Тема Sony Ericsson | Главное меню |
|:---:|:---:|:---:|:---:|
| ![Домашний экран с двумя SIM](screens/home.png) | ![Сетка приложений](screens/nokia.png) | ![Экран ожидания](screens/standby.png) | ![Главное меню с камерой](screens/sony.png) |

![Заставка, профили звука, открытые приложения и обновление ПО](screens/symlinux.png)

## Установка на CT07

| Что установлено | Как обновиться |
|---|---|
| SymLinux 0.5.0 или 0.5.1 | Откройте **Настройки → Обновление ПО**. Можно использовать [подписанный пакет 0.5.2](https://github.com/Ssss4562/ct07-buildroot/releases/download/v0.5.2/SymLinux-CT07.ota) без сети. |
| Полная версия 0.4.0 | Для первого перехода используйте [OTA через ADB](ota/README.md). Контакты и файлы сохранятся. |
| Android или другая система | Сверьте разметку и следуйте [инструкции для трёх образов](release/install/IMAGES.md). |

**Полная прошивка стирает диски C и E**, включая SMS, контакты, медиа и сохранения. Сделайте резервную копию. В SP Flash Tool выберите **Download Only** и только разделы boot, system и userdata. Не форматируйте весь чип.

**[Скачать system.img](https://github.com/Ssss4562/ct07-buildroot/releases/download/v0.5.2/system.img)** · [boot.img](https://github.com/Ssss4562/ct07-buildroot/releases/download/v0.5.2/boot.img) · [userdata.img](https://github.com/Ssss4562/ct07-buildroot/releases/download/v0.5.2/userdata.img) · [SHA256SUMS](https://github.com/Ssss4562/ct07-buildroot/releases/download/v0.5.2/SHA256SUMS) · [Инструкция](release/install/IMAGES.md)

В system.img включены 123 заводских файла CT07. Калибровки и идентификаторы берутся с самого телефона. Переход через OTA проверен на CT07. Чистую установку 0.5.2 через SP Flash Tool на телефоне пока не проверяли.

## Документация и разработка

* [Управление и приложения](docs/guide.md) · [Настройка клиентов](clients/README.md) · [Разработка CT Apps](ctapp/README.md)
* [Сборка, симулятор и тесты](BUILD.md) · [Канал OTA](https://github.com/Ssss4562/ct07-buildroot/tree/ota-ct07) · [Сообщить об ошибке](https://github.com/Ssss4562/ct07-buildroot/issues)

В ветке main после 0.5.2 появились [заставки, анимация GIF в галерее, список дел и подсветка клавиатуры](docs/guide.md#в-разработке-после-052). Эти изменения пока не входят в опубликованные образы 0.5.2.

## Лицензия

Собственный код и документация SymLinux доступны по [лицензии MIT](LICENSE), если для файла не указаны другие условия. Например, [драйвер проверки камеры](camera/probe/ct07id.c) и [адаптер MRE](mre/main.rs) сохраняют свои лицензии GPL. MIT не распространяется на заводские файлы, сторонние библиотеки, шрифты, графику, звуки и образ прошивки в целом. См. [сведения о компонентах](BUILD.md#компоненты).
