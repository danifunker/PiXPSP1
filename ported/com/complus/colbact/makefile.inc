# the resources of the CD image of colbact.dll (its version) as a resource file: in $(O), and where
# the link of the component takes its libraries (obj/xp/lib of the component)
$(O)\colbact.res:
    perl /work/RASPI/tools/xpres.pl /work/xpcdfiles/colbact.dll $(O)\colbact.res /work/RASPI/obj/xp/lib/com/complus/colbact/colbact.res
