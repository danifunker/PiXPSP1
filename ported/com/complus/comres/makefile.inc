# the resources of the CD image of comres.dll as a resource file: in $(O), and where the link of
# the component takes its libraries (obj/xp/lib of the component)
$(O)\comres.res:
    perl /work/RASPI/tools/xpres.pl /work/xpcdfiles/comres.dll $(O)\comres.res /work/RASPI/obj/xp/lib/com/complus/comres/comres.res
