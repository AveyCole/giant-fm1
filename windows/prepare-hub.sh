cp "$S/hub.c" src/hub.c
cp "$D/dlfcn.h" .
python3 - <<'PY'
from pathlib import Path
p=Path("src/hub.c")
s=p.read_text().replace('#include <jni.h>', '#define fetch desktop_fetch\nextern bool desktop_fetch(const char*,const char*,char*,int);').replace('static JavaVM *vm;','').replace('static jobject act;','')
s=s[:s.index("static bool fetch(")]+s[s.index("static char *read_file"):]
s=s.replace('vm = (JavaVM *)javaVM; act = (jobject)activity;', '').replace("mkdir(hubDir, 0770)","mkdir(hubDir)").replace("mkdir(fw, 0770)","mkdir(fw)")
s=s.replace("bool fm1 = false;",'''const char *bn=strrchr(pkg,'/');bn=bn?bn+1:pkg;
        if(!*id||strpbrk(id,"/\\\\:")||strstr(id,"..")||strpbrk(bn,"\\\\:")||strlen(bn)<6||strcmp(bn+strlen(bn)-5,".fwsc"))continue;
        bool fm1 = false;''')
s=s.replace('FILE *f = fopen(path, "w")','FILE *f = fopen(path, "wb")')
s=s.replace('if (sel >= 0) {','if(sel>=n)sel=-1;\n    if (sel >= 0) {')
p.write_text(s)
PY
sed '/^static atomic_uint/,$d' "$D/voice.c" >compat.c
$C $F -c "$D/net.c" compat.c src/{fw_open,fw_hub,hub,firmware}.c 2>hub.log || { head -22 hub.log; exit 1; }
