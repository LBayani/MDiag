# Development

| Folder | Contents |
|---|---|
| `Plugin` | App source and assets. `car_link.c`: protocol choice and session, `car_qnx.c`: mtp03 channel, `source_car.c`: values and faults, `app.c`: screen |
| `Tools` | Build, tests, asset scripts, `MDiag_Backdrops` (Rust) |
| `dist` | Ready files: USB archive, plugin alone, converter |
| `IMG` | Source pictures for the backdrops |
| `template` | Car template and prompt |

Comments in the source are in Russian.

## Plugin

Needs Python 3, `gcc-sh4-linux-gnu` and `CFW-sdk.zip` 0.12.0 from the [CFW releases](https://github.com/josemalm32/cic-plugin-framework/releases).

```sh
python Tools/build.py SDK_FOLDER          # result: Plugin/dist/mdiag.zip
sh Tools/test.sh SDK_FOLDER CFW_REPO      # both protocols against a simulated car, Linux
python Tools/translate_dtc.py             # English fault texts from Tools/dtc_src
python Tools/make_assets.py               # backdrops and icons from IMG
```

`build.py` allows four libc functions outside the SDK list, needed for the QNX channel: `name_open`, `name_close`, `MsgSend_r`, `TimerTimeout`.

## Connection

- `mtp03`: QNX channels `mtp03-in` and `mtp03-out`.
- `moip`: the CFW service `cfwdiagd`, TCP 127.0.0.1:10200. It passes only reading and clearing.
- `auto`: MOIP first, then mtp03. The one that gets an answer from an ECU is remembered in `CFW_DATA/mdiag/link`.

Only the requests listed in `allowed()` of `car_link.c` reach the car.

## MDiag Backdrops

On Windows: `cargo build --release` in `Tools/MDiag_Backdrops`. Without a window: `MDiag_Backdrops.exe --convert c_day.img picture.jpg FOLDER`.
