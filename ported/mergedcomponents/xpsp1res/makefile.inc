# the resources of the CD image of xpsp1res.dll as a resource file: in $(O), and where the link of
# the component takes its libraries (obj/xp/lib of the component)
$(O)\xpsp1res.res:
    perl /work/RASPI/tools/xpres.pl /work/xpcdfiles/xpsp1res.dll $(O)\xpsp1res.res /work/RASPI/obj/xp/lib/mergedcomponents/xpsp1res/xpsp1res.res
