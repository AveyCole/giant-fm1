"""Run cartridges in separate short-lived processes with independent save directories."""
import re,time
import os,sys,subprocess,tempfile,ctypes as c,pathlib,concurrent.futures
if len(sys.argv)>2:
 dll=pathlib.Path(sys.argv[2]).resolve()
 with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
  os.chdir(folder)
  os.add_dll_directory(str(dll.parent))
  d=c.CDLL(str(dll))
  for f in 'rate boot save render buttons keys enc master screen lit_buttons lit_keys dim_buttons dim_keys'.split():getattr(d,'cart_'+f)
  d.cart_screen.restype=c.c_void_p
  d.cart_boot(b'test.save');rate=d.cart_rate()
  buf=(c.c_short*512)()
  d.cart_master(750)
  peak=0
  for i in range(740):
   if i==20 and any(t in dll.name for t in ['obervave','witchbox','sid1','bytemania','fadedsignal']):time.sleep(1.6)
   if i==515:d.cart_buttons(1<<10)
   if i==530:d.cart_buttons(0)
   if i==560:d.cart_keys(7)
   if i==680:d.cart_keys(0)
   if i in [300,390]:d.cart_keys(1<<(12 if i==300 else 16))
   if i in [370,460]:d.cart_keys(0)
   d.cart_render(buf,256)
   if i%8==0:time.sleep(.002)
   if i>=300:peak=max(peak,max(map(abs,buf)))
  screen=d.cart_screen()
  print('rate',rate,'peak',peak,'screen',len(set(c.string_at(screen,115200))) if screen else 0,flush=True)
  d.cart_save(b'test.save')
  os.chdir(os.path.dirname(str(dll)))
else:
 def test(f):
  try:
   r=subprocess.run([sys.executable,__file__,'one',str(f)],capture_output=True,timeout=25)
   measured=re.findall(r'rate [0-9]+ peak [0-9]+ screen [0-9]+',r.stdout.decode(errors='replace'))
   print(f.stem,r.returncode,measured[-1] if measured else 'no readout',flush=True)
  except subprocess.TimeoutExpired:print(f.stem,'TIMEOUT',flush=True)
 with concurrent.futures.ThreadPoolExecutor(3) as pool:list(pool.map(test,[f for f in pathlib.Path(sys.argv[1]).glob('libcart_*.dll') if 'fwsc' not in f.stem]))
