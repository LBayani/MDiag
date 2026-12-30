[![Оставить чаевые](docs/tip.ru.svg)](https://hipolink.net/lbayani/tips)

[English version](README.md)

# MDiag

Живые приборы и коды ошибок на штатном экране **BMW CIC**. Без кабеля и ноутбука, управление с iDrive.

![Приборы](docs/screens/gauges_ru.png)

- **Приборы:** скорость, обороты, температура антифриза и масла, наддув, момент, мощность, давление в рампе, сажевый фильтр и другое. Что показывать в боковых окнах, выбираете сами.
- **Ошибки:** опрос восьми блоков, код с описанием, стирание с подтверждением и только на месте.
- **Две темы:** Классика и M Sport, в ней замер 0-100 км/ч, секундомер круга и момент на передней оси.
- **Два протокола в одной сборке:** `mtp03` (азиатские CIC, ASN) и `MOIP` (обычные CIC, ECE и US). Режим «Авто» сам находит рабочий.
- **Русский и английский**, переключаются на экране.
- **Своя машина на экране:** [шаблон и промпт](#своя-машина-на-экране) в комплекте.

| | |
|---|---|
| ![M Sport](docs/screens/msport.png) | ![Ошибки](docs/screens/faults.png) |
| ![Ошибка](docs/screens/fault.png) | ![Настройки](docs/screens/settings_ru.png) |

Скриншоты сняты на стенде с имитацией данных.

## Совместимость

| | |
|---|---|
| Головное устройство | CIC HIGH, широкий экран 8.8" (1280x480), закодирован `REMOTE_HMI=aktiv`, см. [список кодировок](docs/CODING.ru.md) |
| Фреймворк | CFW 0.12.0, уже в архиве для флешки |
| Параметры двигателя | дизель N47 (DDE7). На других моторах возможны прочерки |
| Блоки | E-серия (KWP2000). F-серия (UDS) не поддержана |

**Проверено в машине:** BMW X1 E84 20d, CIC ASN, версия 0.4.0: связь `mtp03`, приборы, чтение ошибок.
**Пока проверено только на стенде:** всё новое в 0.6.x, включая `MOIP`. Если у вас обычный CIC, напишите в Issues, как работает, и приложите `CFW_DATA/mdiag/car.log` с флешки.

## Установка

Сначала проверьте кодировку CIC: нужна `REMOTE_HMI=aktiv`. Полный список и порядок действий: [docs/CODING.ru.md](docs/CODING.ru.md).

1. Скачайте [`MDiag-0.6.1-USB.zip`](https://github.com/LBayani/MDiag/raw/main/dist/MDiag-0.6.1-USB.zip).
2. Распакуйте в корень пустой флешки **FAT32**. В корне должны лежать `copie_scr.sh`, `CFW` и `plugins`.
3. При желании откройте `plugins/mdiag/setup.ini` и задайте название машины (`car=BMW M3 F80`), язык (`language=ru` или `en`) и протокол (`protocol=auto`, `mtp03` или `moip`). Язык и протокол позже меняются на экране.
4. Остановите машину, включите зажигание, дождитесь загрузки CIC и вставьте флешку.
5. Дождитесь установки и перезапуска CIC. Отчёт: `CFWINSTALL.TXT` на флешке.
6. Откройте **Vehicle Information > MDiag**.

Удаляется плагин в **Settings > CFW**.

Две программы диагностики одновременно не запускайте: закройте INPA, BMW Diagnostics и Live Monitor, в Sport Data выключите Background polling.

## Управление

| iDrive | Действие |
|---|---|
| Влево / вправо | Приборы, ошибки, настройки |
| Вращение | Выбор |
| Нажатие | Открыть или изменить; в M Sport запускает круг |
| Назад | На шаг назад или выход |

## Своя машина на экране

![Шаблон](template/car_template.jpg)

1. Возьмите [`template/car_template.jpg`](template/car_template.jpg) и промпт из [`template/prompt.ru.txt`](template/prompt.ru.txt).
2. Замените три места в `[квадратных скобках]`: машину, цвет, свет.
3. Отдайте картинку и промпт генератору изображений, который принимает референс. Если размер выйдет не 1280x480, конвертер подгонит.
4. На флешке откройте `plugins/mdiag/setup.ini` и впишите модель: `car=BMW M3 F80 Competition`.
5. Откройте [`MDiag_Backdrops.exe`](https://github.com/LBayani/MDiag/raw/main/dist/MDiag_Backdrops.exe) и перетащите картинку в нужное окно: день, ночь, диагностика или спорт.
6. Вставьте флешку с MDiag и нажмите **«Записать на флешку»**: заодно поднимется номер версии, и CIC заметит новое название. Затем вставьте флешку в машину.

![Конвертер](docs/screens/converter_ru.png)

<details><summary>Промпт</summary>

```text
Replace the wireframe car placeholder in the reference image with an ultra-photorealistic [МАРКА, МОДЕЛЬ, ГОД, КОМПЛЕКТАЦИЯ — например: BMW M3 F80 Competition] painted in [ЦВЕТ И ФАКТУРА — например: glossy Yas Marina Blue metallic], with [СОСТОЯНИЕ СВЕТА — например: glowing white LED daytime running lights and illuminated low-beam headlights].

STRICT COMPOSITION & TECHNICAL SPECIFICATIONS:
- Output resolution and aspect ratio: strictly 1280x480 pixels (8:3 ultra-widescreen format for an 8.8-inch automotive display).
- Placement & Scale: Position the new vehicle in the exact spot, scale, and front-left three-quarter angle of the wireframe silhouette on the right side of the frame, leaving the left 60% of the canvas completely pure pitch-black (#000000) negative space for UI widgets.
- Grounding & Reflections: Remove all wireframe lines completely. Anchor the car realistically onto the dark glossy textured asphalt studio floor with deep contact shadows directly beneath all four tires, soft headlight light pools on the asphalt, and smooth realistic reflections of the body and wheels on the floor surface.
- Studio Lighting: Preserve the exact low-key automotive studio lighting with a subtle, soft radial ambient glow behind the vehicle against the pitch-black background.
- Clean Asset: Output strictly the standalone vehicle and studio floor reflections—zero text, zero watermarks, zero UI elements, zero borders.
```

</details>

Обновление плагина возвращает исходные картинки, после него запишите свои заново и снова впишите название. Точки неисправностей расставлены под ракурс шаблона.

## Безопасность

- Плагин отправляет только чтение, стирание и одну команду переднего привода. Список в `Plugin/car_link.c`, остальное отклоняется.
- Стёртые коды вернуть нельзя. Сначала запишите их.
- **Отключение переднего привода** экспериментальное: на E84 его никто не подтвердил. Действует до выключения зажигания и меняет поведение машины. Проверяйте только на закрытой площадке. По MOIP недоступно.
- Всё на ваш страх и риск. Не отвлекайтесь на плагин за рулём.

## Сборка

Описание в [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

## Благодарности

MDiag опирается на работу этих людей. Спасибо!

| Проект | Автор | Что использовано |
|---|---|---|
| [CIC Plugin Framework (CFW)](https://github.com/josemalm32/cic-plugin-framework) | [josemalm32](https://github.com/josemalm32) | Среда запуска, SDK и установщик |
| [BMW Diagnostics](https://github.com/josemalm32/cic-bmw-diagnostics) | [josemalm32](https://github.com/josemalm32) | Каталог описаний ошибок, порядок поиска протокола |
| [CIC Live Monitor](https://github.com/josemalm32/cic-live-monitor) | [josemalm32](https://github.com/josemalm32) | Номера параметров двигателя |
| [CIC xDrive](https://github.com/josemalm32/cic-xdrive) | [josemalm32](https://github.com/josemalm32) | Команда муфты xDrive |
| [BMW CIC Sport Data](https://github.com/wangshihao0726-lang/bmw-cic-sport-data) | [wangshihao0726-lang](https://github.com/wangshihao0726-lang) и участники | Схема связи `mtp03` для ASN |
| [LVGL](https://lvgl.io) | LVGL Kft | Графика |
| [Inter](https://rsms.me/inter/) | The Inter Project Authors | Шрифт |

Автор: [LBayani](https://github.com/LBayani). В разработке помогал ИИ.

## Поддержать

MDiag бесплатный. Если понравился, можно [оставить чаевые](https://hipolink.net/lbayani/tips). Это добровольно и ничего не открывает.

## Лицензия

**Только некоммерческое использование.** Продавать плагин, флешки с ним и платную установку нельзя. В проекте есть работы под MITNC-NC-1.0 и PolyForm Noncommercial 1.0.0: [LICENSE](LICENSE), [NOTICE.md](NOTICE.md), [licenses](licenses).

Проект не связан с BMW AG. BMW, iDrive и xDrive принадлежат правообладателю.
