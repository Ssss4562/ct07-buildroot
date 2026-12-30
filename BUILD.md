# Сборка образа CT07

Сборочные скрипты рассчитаны на Linux x86-64. Сборка не обращается к телефону. Для проверки интерфейса без кросс-компилятора достаточно выполнить `./release/screens` с установленными GCC, libjpeg, заголовками ALSA, Python, Pillow, rsvg-convert и шрифтами DejaVu Sans Condensed.

## Подготовка

- Установите зависимости Buildroot, включая Bash, GNU Make, GCC/G++, binutils, patch, rsync, cpio, wget, curl, Git, CMake, perl, file, tar, gzip, xz, unzip и bc. Для сборки вспомогательных программ нужны также clang, lld, debugfs, readelf, aarch64-linux-gnu-gcc со статической glibc и Python с pyelftools. Для FreeJ2ME нужен JDK с поддержкой javac --release 8.
- Проверьте путь к DejaVu. Переменная `FONTS` указывает на каталог с DejaVuSansCondensed.ttf и DejaVuSansCondensed-Bold.ttf. По умолчанию используется `/usr/share/fonts/TTF`. При другом пути к тексту лицензии задайте `DEJAVU_LICENSE`.
- Положите свою копию заводского раздела system от CT07 в `~/ctyon/system.img`. Нужен обычный образ ext4, читаемый debugfs. Для Android sparse сначала используйте simg2img. Сборщик камеры извлекает 32-битные библиотеки в work/capture. В публичный ramdisk входит только проверочная сумма архива и клиент камеры.
- Скрипт `release/deps` использует каталог `~/pmos-ct07`. Он проверяет ревизии трёх проектов и не переключает уже существующие репозитории. Для утилит WMT можно задать `WMT_CC` с путём к aarch64-linux-gnu-gcc. Для этой сборки использовался Linaro 4.9.4.

```sh
./release/deps
./build --public
(cd dist/public && sha256sum -c SHA256SUMS)
python3 release/kit.py
(cd dist/public && sha256sum -c ct07-buildroot-kit.zip.sha256)
```

Исходный образ ядра скачивается из [релиза CT07 ML3](https://github.com/Ssss4562/pmos-ct07/releases/tag/v4.0.0-ml.3). Используются ядро 3.18.140 #2 и DTB из ct07-boot64-v3-pcm.img. Упаковщик проверяет SHA-256 исходника, идентификатор Android boot v0, состав initramfs и ограничение раздела в 16 МиБ. [Сборка ядра из исходников](https://github.com/Ssss4562/pmos-ct07/blob/21f907e0a8a3243cef0c94f09c1faae07ec81438/BUILD.md).

## Проверки

```sh
./scripts/ui
./test
./release/screens
export QEMU_KERNEL=/path/to/arm64/virt/Image
./scripts/qemu-test
./adb/qemu-test --untrusted
./adb/qemu-test --once
./adb/qemu-test --remember
./java/qemu-test
```

Проверки QEMU используют последний собранный rootfs и ARM64-ядро с поддержкой virtio, virtio-console, devtmpfs и initramfs. На ПК требуются qemu-system-aarch64 и adb. Для тестов ADB запустите `adb start-server` и проверьте наличие `~/.android/adbkey.pub`. В виртуальной машине ввод с клавиатуры заменяется тестовым ответом на запрос. Скрипт сверяет отпечаток, проверяет отказ или доступ к shell и двустороннюю передачу файла. На настоящем CT07 после физического подтверждения доступа выполните `./adb/live-test`.

Скрипт `java/qemu-test` проверяет запуск Keys.jar в публичном rootfs с временным JRE без userdata. Для проверки аудио на подключённом CT07 используйте `./audio/test`. Скрипт направляет выход декодера в файл через ALSA null и проверяет уровни, стереоканалы и отсутствие перегрузки. Уровни рассчитаны для штатных мелодий из sounds.

## Локальная конфигурация

В каталоге `scripts/` скрипты `phone`, `wait-usb`, `boot`, `update-*` и `install-java` предназначены для подготовленного стенда. Они предполагают конкретный USB-порт 1-4 и локальный SSH-ключ. Для пробы публичного образа достаточно fastboot и ADB по инструкции в README.

Личная сборка выбирается командой `./build` при наличии `private/userdata.uuid`. Без `private/volumes.conf` она ожидает собственную установку postmarketOS v3 с проверенным UUID и маркером CT07 direct ext4 v1, локальный образ v3 #2, собственный открытый ключ SSH и проверенные прошивки WMT. Каталог `/userdata/ct07-camera` должен содержать соответствующий `system.tgz`. Дополнительные среды Java готовит `./java/prepare`. Для публичного образа используйте только `./build --public` и файлы из `dist/public`.

## Установка на двух разделах

Для уже подготовленного CT07 файл `private/volumes.conf` содержит две строки с UUID ext4. Первая относится к system (mmcblk0p20, 2523136 секторов), вторая к userdata (mmcblk0p22, 3668992 сектора). Скрипт `/etc/volume` проверяет имя, размер, UUID и маркер на разделе, подключённом только для чтения. Автоформатирования нет. При несовпадении идентификаторов данные на другом разделе не создаются.

В корне system лежат `.ct07-system-v1` с UUID, `ct07-storage`, `ct07-camera/system.tgz`, `ct07-runtime`, `opt/ct07-desktop/wifi/wifi.conf` и файлы модема в `etc/firmware`. В userdata нужны `.ct07-userdata-v1` и каталог `files`. Конфигурация привязана к этому телефону. Перед миграцией нужны отдельные проверенные копии boot, system, userdata и компонентов производителя. Изменять разделы в рамках пробной загрузки не требуется.

При первом старте новой сборки файлы /usr копируются из boot в `/ct07-system/os/current/usr` и подключаются поверх /usr. Предыдущая версия остаётся в каталоге с окончанием .previous. Настройки подключаются в /run/phone. Внутренний диск доступен в /run/internal, карта в /run/card. Локальные UUID и ключи исключаются при сборке с CT07_PUBLIC=1.

После `./scripts/ui` запустите `./test` и `./scripts/test-media`. Дополнительная проверка требует FFmpeg, Pillow, libxml2, ALSA и libjpeg. Она использует искусственные кадры и виртуальный аудиовход.

## GPS

Команда `./gps/build` собирает службу mnld для musl из версии mtk-oss, заданной в `release/deps`. Служба использует драйверы STP и WMT. В двухтомной установке положите собственную заводскую библиотеку `/lib/libmnl.so` из system.img в `/ct07-system/ct07-gnss/libmnl.so`. При штатной разметке скрипт ищет её на system, подключая раздел только для чтения. Библиотека проверяется по SHA-256 и служит источником данных для микросхемы. В публичный образ она не включается. Калибровка читается с nvdata в закрытый каталог в /run.

Команда `./gps/test-sky` проверяет решение по трём синтетическим наборам спутников и отказ при недостаточных данных. Для теста на устройстве соберите `gps/check.c` с теми же параметрами компиляции, что и src/phone.c в `./scripts/ui`. Тест включает приёмник для короткого сеанса, проверяет передачу данных и остановку, печатает только счётчики. Для запуска нужен свободный приёмник на установленной сборке.

## Зарядка при выключенном телефоне

Для этой функции требуется новый boot с обновлённым initramfs. После сборки выполните `./test`, `./scripts/qemu-test` и `./scripts/test-charge`. Последний тест использует тот же QEMU_KERNEL, что и обычный тест. Он проверяет выбор режима, отрисовку нескольких уровней заряда и раннюю ветку запуска в QEMU. Отключение кабеля и работа кнопки питания требуют проверки на самом CT07.

В режимах загрузчика 8 и 9 скрипт `/etc/ct07-init` запускает `ct07 --offline-charge` до монтирования накопителей. В остальных известных режимах используется обычная загрузка. Уровень и статус читаются из `/sys/class/power_supply/battery`. Управление зарядным током остаётся в ядре.

## MRE

Для двухтомной сборки обновите оболочку через `./scripts/ui` и установите её на C. Нужны компилятор Buildroot, Clang, LLD, Python 3, Rust stable с целью aarch64-unknown-linux-musl, Git, qemu-aarch64 и ADB. На ПК используйте обычного пользователя.

```sh
rustup target add aarch64-unknown-linux-musl
./mre/build
./mre/check
./mre/install
./mre/check --device
```

Сборка использует [VxpEmu](https://github.com/AloysHF/VxpEmu/tree/db7a2abb238120bfcf805835d5d77ead366432d9) под GPL-3.0-or-later и локальные исправления загрузки GCC VXP. Скрипт установки проверяет хеши, помещает исполняемый файл в `/ct07-system/ct07-mre` и пример Pixel в `/run/internal/MRE`. Существующие одноимённые VXP с другим содержимым сохраняются, установка останавливается. Тест на телефоне открывает Pixel через код файлового менеджера, проверяет смену кадра после нажатия и выход. Он не использует экран телефона.

При желании положите [Calculator.vxp из релиза 1.2.0](https://github.com/LongInfinity/mre-calculator/releases/tag/v1.2.0) и [лицензию MIT](https://github.com/LongInfinity/mre-calculator/blob/HEAD/LICENSE) в `work/mre/` под именами `Calculator.vxp` и `Calculator.LICENSE`. Запустите `./mre/install --calculator`.

Оболочка открывает обычный файл до 16 МиБ и передаёт его через дескриптор 3. До разбора файла процесс переходит в chroot каталога `saves`, сбрасывает группы и права до UID/GID 11004. Лимит адресного пространства 128 МиБ, отдельного записываемого файла 8 МиБ. Используйте приложения из доверенных источников. Android и Java для MRE не требуются.

## Android ART

Этот модуль требует установленной двухтомной системы с актуальной оболочкой из `./scripts/ui`. Загрузочный раздел и userdata при установке ART не меняются. Нужны собранный Buildroot с компилятором AArch64, Python 3, debugfs, readelf, zip, JDK 17, Android SDK Platform 23, Build Tools с d8, aapt, zipalign и apksigner, а также NDK с компилятором ARMv7 API 23. Все пути ниже абсолютные. Для переноса используйте доверенное подключение ADB к CT07.

```sh
export SYSTEM_IMG="$HOME/ctyon/system.img"
export ANDROID_HOME="$HOME/android-toolchain"
export BUILD_TOOLS="$ANDROID_HOME/build-tools"
export ANDROID_NDK_HOME="$ANDROID_HOME/ndk"
export ANDROID_JAR="$ANDROID_HOME/platforms/android-23/android.jar"
./art/build
./art/install
./art/check
```

Сборка проверяет SHA-256 исходного заводского образа. Из него локально извлекаются 32-битная виртуальная машина, предкомпилированные системные классы, библиотеки, ресурсы и шрифты. Не публикуйте `work/art6/runtime.tgz` или исходную прошивку. Для демонстрационного APK генерируется временный ключ. Первая установка требует 290000 КиБ свободного места для архива и распаковки на system. Скрипт отказывается перезаписывать существующий каталог `/ct07-system/ct07-art`. После установки там занято около 150 МиБ.

Проверка `./art/check` запускает выбранную при сборке версию демонстрационного APK без захвата физического экрана. Она сравнивает кадры после управления клавиатурой и мышью, сохраняет `work/art6/art-check.ppm` и проверяет выход. Команда `./test` проверяет таймеры, границы экрана, свайпы и перетаскивание на ПК.

### Другие тестовые приложения

Закройте приложение красной трубкой. Команда `./art/load /путь/к/своему.apk` заменяет единственный APK на телефоне. Вернуть калькулятор можно командой `./art/load work/art6/demo.apk`. Сохраняйте свои APK на ПК. Проверка подписи не устанавливает доверие к автору. Загружайте только собственные доверенные сборки.

Поддерживается узкий набор API 23. Стартовая Activity выбирается по MAIN и LAUNCHER из двоичного AndroidManifest.xml. Вызывается onCreate, поддерживается один программно созданный View с отрисовкой на Canvas 240×320 и событиями KeyEvent и MotionEvent. Перерисовка идёт при обработке ввода. Полного жизненного цикла Android, системного диспетчера окон, установки нативных библиотек приложения и фоновых служб нет.

Процесс запускается под UID 11002 в отдельном пространстве монтирования. Системные файлы доступны только для чтения, /data создаётся в tmpfs для каждого запуска. Разделы пользователя, модем, Binder и framebuffer напрямую не подключаются. Эта изоляция не рассчитана на недоверенный код. В частности, нет отдельного сетевого пространства имён и модели разрешений Android.

## notPipe

Сначала установите ART и обновите оболочку. Сборка использует тот же SDK, JDK и компилятор Buildroot, что и ART, а также git, curl, make и tar. Закройте приложение перед установкой.

```sh
./notpipe/build
./notpipe/install
./notpipe/check
```

Сборка берёт [исходники notPipe](https://github.com/gohoski/notPipe/tree/1cc6d1201c5d977f2e6112f2bcfc6f49768011e0) для API TypeType и Invidious, моделей данных, HTTP-запросов и NNJSON. Лицензии notPipe и NNJSON вложены в APK. Скрипт `notpipe/ffmpeg` загружает FFmpeg 6.1.5, сверяет SHA-256 по Buildroot и собирает минимальный набор библиотек для ARM64. Для пересборки медиамодуля используйте `./notpipe/native`. APK и вспомогательные программы устанавливаются в `/ct07-system/ct07-art/notpipe`. Проверка запускает приложение без сети и без звука, вводит текст и сравнивает кадры после сброса.

Это порт с отдельной Activity для 240×320 и управлением с клавиатуры. Обычный APK 0.3.0 ожидает инициализацию Android Application и ConfigManager, которые общая среда CT07 не выполняет. Порт поддерживает поиск, выбор, воспроизведение и паузу. Вход в аккаунт, подписки и трансляции не реализованы.

Сетевой процесс с UID 11003 выполняет HTTPS-запросы к серверам из `notpipe/servers` через libcurl, загружает видео во временный файл в /run и декодирует его через FFmpeg. Только выделенный аудиопроцесс открывает ALSA для воспроизведения PCM. При закрытии приложения файл освобождается. Запуск из обычного пункта Android APK не создаёт этих процессов.

## Компоненты

- [Buildroot 2026.02.3](https://buildroot.org/downloads/buildroot-2026.02.3.tar.xz) и конфигурация в `ct07_defconfig`. Команда `./scripts/br legal-info` собирает информацию о пакетах Buildroot.
- [MTK OSS](https://github.com/nomorecoolnicknames/mtk-oss) и [дерево поставщика CT07](https://github.com/nomorecoolnicknames/android_vendor_ctyon_ct07) нужны для модема, звука и запуска WMT.
- [FreeJ2ME](https://github.com/hex007/freej2me/tree/eb4ac87e9a0b212ba701691eb67ee4892b2b1173) собирается с адаптером java/CT07.java. Архив [Zulu JRE 8u514 для musl AArch64](https://cdn.azul.com/zulu/bin/zulu8.98.0.201-ca-jre8.0.514-linux_musl_aarch64.tar.gz) проверяется по SHA-256 и поставляется без изменений под именем ct07-java.tgz. Уведомления и лицензии включены в ZIP.
- ADB основан на android-tools из Buildroot. Изменения собраны в `adb/prepare.py` и `adb/auth.c`. Проверка подписи использует mbedTLS.
- [uMTP-Responder](https://github.com/viveris/uMTP-Responder) 1.8.1, [BTstack](https://github.com/bluekitchen/btstack), stb_image и DejaVu распространяются на условиях своих лицензий. См. также `/usr/share/licenses` в образе. Сборка предназначена для некоммерческого тестирования.
