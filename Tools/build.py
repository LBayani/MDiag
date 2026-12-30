"""Сборка MDiag для машины: python Tools/build.py ПАПКА_SDK
Штатный cfw.py с одним отличием: приложению разрешены четыре функции libc, через которые идёт канал QNX mtp03.
CFW не даёт приложениям прямого доступа к каналам, поэтому в списке SDK этих функций нет; сам SDK не меняется."""
import sys
from pathlib import Path
sdk = Path(sys.argv[1]).resolve(); sys.path.insert(0, str(sdk))
import cfw
EXTRA = {'name_open', 'name_close', 'MsgSend_r', 'TimerTimeout'}
symbols = cfw.app_symbols
def app_symbols(path):
    exported, undefined, needed, sysv = symbols(path)
    print('QNX:', ', '.join(sorted(undefined & EXTRA)))
    return exported, undefined - EXTRA, needed, sysv
cfw.app_symbols = app_symbols
project = Path(__file__).resolve().parent.parent / 'Plugin'
cfw.build(sdk, project, 'sh4'); cfw.package(sdk, project)
