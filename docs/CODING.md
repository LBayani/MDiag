# Coding required for MDiag

Only one coding parameter is mandatory. It belongs to the head unit: module `CIC` (`HU_CIC`), section `HMI`.

## Mandatory

| Parameter | Value | Why |
|---|---|---|
| `REMOTE_HMI` | `aktiv` | Without it the CIC does not load third-party plugins: neither CFW nor MDiag shows up in the menus |

CFW, MDiag and the USB installer do not change the coding. Do it beforehand.

## Check, but do not change

| Parameter | Value | Why |
|---|---|---|
| `DISPLAY_VARIANTE` | `breites_display` | Wide 8.8" screen. MDiag is drawn for 1280x480. The parameter must match the real screen: coding does not turn a narrow screen into a wide one |

## Present in the tested car, but not mandatory

Read from a BMW X1 E84 20d with CIC ASN on 2026-12-30. MDiag works in this car. Whether it needs the parameters below has not been tested separately, and the CFW documentation does not ask for them. There is no need to change them for MDiag.

| Parameter | Value in the car |
|---|---|
| `A4A` | `aktiv` |
| `A4A_REMOTE_APPS` | `aktiv` |
| `TERMINAL_UI` | `aktiv` |
| `CONNECTED_DRIVE` | `nicht_aktiv` |

`SVS=aktiv` from CarPlay and Android Auto guides concerns voice and the microphone. MDiag does not use them.

Reading values and faults needs no coding, and nothing has to be coded in the engine, gearbox or DSC units either.

## How to code it (E series, NCS Expert)

Any other tool that can change CIC parameters will do as well.

1. Connect a charger and switch the ignition on. Do not start the engine.
2. Read the coding of the `CIC` module and **keep the original `FSW_PSW.TRC`** in a separate folder. This is your way back.
3. Make `FSW_PSW.MAN` from a copy, find `REMOTE_HMI` and change `nicht_aktiv` to `aktiv`. Leave everything else alone.
4. Write the coding to the `CIC` module only. Do not interrupt the writing.
5. Restart the CIC, read the coding again and make sure it says `REMOTE_HMI = aktiv`.
6. Install MDiag from the stick.

An empty `FSW_PSW.MAN` or one from another car can reset or spoil the CIC settings. Never write a file from another car. You change the coding at your own risk.

## If MDiag does not appear

1. Read the coding and check `REMOTE_HMI`.
2. Look at `CFWINSTALL.TXT` on the stick.
3. If CFW is present in **Settings** but MDiag is not, the coding is correct and the installation is the cause.

Sources: the [CFW requirements](https://github.com/josemalm32/cic-plugin-framework/blob/main/docs/user/install.md) and the coding of the tested car.
