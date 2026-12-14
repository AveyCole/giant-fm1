import base64,gzip,json,pathlib
p=pathlib.Path("docs")
for name in ("cart_art","robot","chicken","potato","radio"):
 data=(p/(name+".bin")).read_bytes()
 packed=base64.b64encode(gzip.compress(data,compresslevel=4,mtime=0)).decode()
 (p/(name+".model.json")).write_text(json.dumps(packed),encoding='ascii')
 assert gzip.decompress(base64.b64decode(packed))==data
