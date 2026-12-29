"""Use the CT07 vendor's speech settings from the local offline firmware."""
from pathlib import Path
import sys,runpy
root=Path.home()/'pmos-ct07'
tools=root/'mtk-oss/tools'
sys.path.insert(0,str(tools))
m=runpy.run_path(str(tools/'audio-extract.py'))
fp,elf=m['load_elf'](str(root/'android_vendor_ctyon_ct07/proprietary/lib/libcustom_nvram.so'))
with open('work/voice/settings.h','w') as f:
 for name,n in [('speech_custom_default',1444),('speech_hac_param_custom_default',650),('wb_speech_custom_default',2416)]:
  data=m['read_symbol_bytes'](elf,m['find_symbol'](elf,name))
  assert len(data)==n
  print('static const unsigned char '+name+'[]={'+','.join(map(str,data))+'};',file=f)
fp.close()
