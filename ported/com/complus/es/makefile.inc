# the public interfaces of COM+ Events, whose proxies es.dll carries: eventsys.idl of the SDK,
# compiled here as SOURCES names it ($(O)\eventsys.idl)
{$(SDK_INC_PATH)}.idl{$(O)}.idl:
    copy $** $@
