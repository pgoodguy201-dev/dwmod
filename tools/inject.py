#!/usr/bin/env python3
"""把 libdwmod.so 注入 APK：改 libmain.so 的 DT_NEEDED，替换/新增 so，输出 unsigned.apk"""
import sys, os, zipfile, shutil, tempfile
import lief

def main(src_apk, mod_so, out_apk):
    work = tempfile.mkdtemp()
    zin = zipfile.ZipFile(src_apk)
    # 1) 改 libmain.so
    libmain = zin.read("lib/arm64-v8a/libmain.so")
    p = os.path.join(work, "libmain.so")
    open(p, "wb").write(libmain)
    elf = lief.parse(p)
    before = list(elf.libraries)
    if "libdwmod.so" not in before:
        elf.add_library("libdwmod.so")
    elf.write(p)
    chk = lief.parse(p)
    print("NEEDED:", list(chk.libraries))
    # 2) 重打包
    with zipfile.ZipFile(out_apk, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as zout:
        for it in zin.infolist():
            data = zin.read(it.filename)
            if it.filename == "lib/arm64-v8a/libmain.so":
                data = open(p, "rb").read()
            zout.writestr(it, data)
        zout.write(mod_so, "lib/arm64-v8a/libdwmod.so")
    shutil.rmtree(work, ignore_errors=True)
    print("输出:", out_apk, os.path.getsize(out_apk))

if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3])
