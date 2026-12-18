# roytam: one recipe for both ports (build/get-apps.sh). PORTS names the ports it exists for; the section of
# the port being made ($PORT) says how it is got.
PORTS="arm64"
case $PORT in
arm64)
    # roytam1's programs that stand alone in \NT4APPS\APPS, for the ARM64 port: the same commits of github.com/roytam1
    # the 32-bit card's builds came from (BigDisk/nt4work/roytam, build.sh), unchanged, built with the kit as that
    # script built them with the PINT SDK. What the PINT build supplied there in compat/ the kit has (stdint.h, the
    # C99 and fopen_s of a64rt.lib, MFC's afxres.h and winres.h); ntldd gets the IMAGE_DELAYLOAD_DESCRIPTOR of its own
    # libntldd.h, which it defines only for old compilers and which XP's winnt.h has not.
    DEST=NT4APPS/APPS
    ONLY="NTLDD.EXE NTLDDGUI.EXE VNCSCLNT.EXE PICVIEW.EXE 16EDIT.EXE GREENPAD.EXE"
    fetch() {
        local r c
        for r in ntldd:ca5f2b9d17de020b1b44869f825b05beaf8d4b08 vncsclnt:bf6ba1fdb25ce36c21150db6cb6b62ad70c3ecf5 \
                 stbiview:b256a27bf30072b57fdbfefd609232679e59dbd1 16Edit:4296e14144d8c1f1aff8ac7fce3d75b4ab743f11; do
            c=${r#*:} r=${r%%:*}
            git clone -q "https://github.com/roytam1/$r" "$r" && git -C "$r" checkout -q "$c"
        done
        # (rtoss is large: GreenPad-vc4 alone, without the blobs of the rest)
        git clone -q --filter=blob:none --no-checkout https://github.com/roytam1/rtoss rtoss
        git -C rtoss sparse-checkout set GreenPad-vc4 && git -C rtoss checkout -q 594305d576bc64ea3418743484387a31b02c506e
    }
    build() {
        sed -n 13,32p ntldd/libntldd.h > ntldd/a64idd.h
        grep -q "IMAGE_DELAYLOAD_DESCRIPTOR, \*PIMAGE_DELAYLOAD_DESCRIPTOR;" ntldd/a64idd.h
        (cd ntldd && "$A64" "cl -nologo -O2 -FIwindows.h -FIa64idd.h ntldd.c libntldd.c -Fentldd.exe && cl -nologo -O2 -FIwindows.h -FIa64idd.h ntlddgui.c libntldd.c -Fentlddgui.exe user32.lib gdi32.lib comdlg32.lib shell32.lib")
        (cd vncsclnt && "$A64" "rc -nologo -r resource.rc && cl -nologo -Ox vncsclnt.c VNC.C D3DES.C resource.res user32.lib gdi32.lib wsock32.lib")
        (cd stbiview && "$A64" "rc -nologo -r picview.rc && cl -nologo -Ox -I. picview.c picview.res user32.lib comdlg32.lib gdi32.lib shell32.lib")
        (cd 16Edit && "$A64" "rc -nologo -r -l 0x407 -d NDEBUG -i . -i \$KIT/inc/mfc42 -fo rsrc.res rsrc.rc && cl -nologo -W3 -EHsc -I. -DWIN32 -DNDEBUG -D_WINDOWS -D_MBCS -O1 16EditLoader.cpp Common.cpp CPathString.cpp DialogProc.cpp File.cpp HexEditWnd.cpp list.cpp OFN.cpp WideChar.cpp rsrc.res -Fe16Edit.exe kernel32.lib user32.lib gdi32.lib winspool.lib comdlg32.lib advapi32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib comctl32.lib -link -subsystem:windows")
        (cd rtoss/GreenPad-vc4 && "$A64" "rc -nologo -r -l 0x411 -d NDEBUG -i rsrc -i \$KIT/inc/mfc42 -fo gp_rsrc.res rsrc/gp_rsrc.rc && cl -nologo -W3 -O1 -Ikilib -DNDEBUG -DWIN32 -D_WINDOWS -DUNICODE -D_UNICODE -DSTRICT -DNO_MLANG -DTARGET_VER=350 -DNO_ASMTHUNK GpMain.cpp OpenSaveDlg.cpp RSearch.cpp Search.cpp ConfigManager.cpp kilib/*.cpp editwing/*.cpp gp_rsrc.res -FeGreenPad.exe kernel32.lib user32.lib gdi32.lib winspool.lib comdlg32.lib advapi32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib comctl32.lib -link -subsystem:windows")
    }
    put() {
        cp ntldd/ntldd.exe "$O/NTLDD.EXE"; cp ntldd/ntlddgui.exe "$O/NTLDDGUI.EXE"; cp vncsclnt/vncsclnt.exe "$O/VNCSCLNT.EXE"
        cp stbiview/picview.exe "$O/PICVIEW.EXE"; cp 16Edit/16Edit.exe "$O/16EDIT.EXE"; cp rtoss/GreenPad-vc4/GreenPad.exe "$O/GREENPAD.EXE"
    }
    ;;
esac
