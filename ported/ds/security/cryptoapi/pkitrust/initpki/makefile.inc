# PiXP: the roots that setup adds to the local machine's AuthRoot store (initpki.cpp,
# AddLocalMachineRootCertificates, of the resource IDR_AUTHROOTS): those of Mozilla's root program today,
# curl's cacert.pem (third_party/mozilla-roots), in place of certs\authroots.sst of 2002, whose roots
# have mostly expired. Only the roots of an RSA key: XP's crypto providers have no elliptic curves
# (GAPS.md). Each is trusted for server authentication, as Mozilla trusts the roots of the bundle.
$(O)\authroots.sst: /work/RASPI/third_party/mozilla-roots/cacert.pem /work/RASPI/tools/xpsst.pl
    perl /work/RASPI/tools/xpsst.pl -rsa -eku 1.3.6.1.5.5.7.3.1 -report $(O)\authroots.txt $(O)\authroots.sst /work/RASPI/third_party/mozilla-roots/cacert.pem
