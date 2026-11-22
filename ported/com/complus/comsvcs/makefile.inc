# the resources of the CD image of comsvcs.dll as a resource file (the type libraries of the COM+
# Services, the registry scripts of its classes, the WMI MOF of its events, the version): in $(O),
# and where the link of the component takes its libraries (obj/xp/lib of the component)
$(O)\comsvcs.res:
    perl /work/RASPI/tools/xpres.pl /work/xpcdfiles/comsvcs.dll $(O)\comsvcs.res /work/RASPI/obj/xp/lib/com/complus/comsvcs/comsvcs.res
