# Signing drivers for PiXP

Windows XP checks every driver package it installs against a security catalog (`.cat`): a signed list of the
hashes of the package's files. The files of a PiXP card are in catalogs signed under the project's own test
root (`sign/` at the top of the repository; its private key is public too). This directory is for everybody
else: a second root and signer whose private key is **published here on purpose**, the way the Windows DDK
shipped a test certificate, and a script that makes a catalog with it. Nobody has to ask the project for
anything, and what the port ships stays distinguishable from the drivers of others by its signer.

## What a signature from this key means

Only that the files are the ones the catalog was made of. The key is public, so the signature says nothing
about who built the driver or whether it can be trusted: anyone can make one (the same holds for the
port's own root). Do not treat "signed" in Device Manager as an
endorsement when the signer is *PiXP Developer Test Signer*.

## Signing a driver package

1. In the `[Version]` section of the INF, name the catalog:

       [Version]
       Signature   = "$WINDOWS NT$"
       ...
       CatalogFile = mydriver.cat

2. Make the catalog of the INF and every file it installs (perl and openssl are needed):

       sdk/driversign/sign-driver.sh mydriver.cat mydriver.inf arm64/mydriver.sys

   The catalog holds hashes, so make it last: any change to the INF or a binary afterwards needs a new one.

3. Ship the catalog beside the INF. When the package is installed through the INF (Add Hardware, `setupapi`,
   `UpdateDriverForPlugAndPlayDevices`), Windows finds it by `CatalogFile=` and installs it with the driver.

For files that are replaced without an INF (an update of a driver already on the system), add the catalog by
hand on the target: `pixpcat add mydriver.cat` (`pixpcat verify FILE` shows what a file verifies against,
`pixpcat list` the catalogs added).

## On the target

A PiXP system trusts the developer root if its setup installed it: cards built since the root was added carry
it as `pixpdev.cer` and GUI setup adds it to the root store with the usages of the driver policy, beside the
project's root. Older installs do not have it; there the package installs as an unsigned one (PiXP's cards set
the driver signing policy to Ignore, so it still installs, without a prompt).

## Files

| File | |
|---|---|
| `sign-driver.sh` | makes and signs a catalog (`PIXP_SIGN_KEY`, `PIXP_SIGN_CERT`, `PIXP_SIGN_ROOT` name another signer) |
| `keys/pixp-dev-root.cer`, `keys/pixp-dev-root.key` | the developer root (DER) and its key (PEM): public |
| `keys/pixp-dev-signer.cer`, `keys/pixp-dev-signer.key` | the signer under it, with the usages XP's driver policy asks for: public |
| `../../tools/xpmakecat.pl` | the catalog writer the script calls; copy it beside the script to use this directory alone |

RSA 2048 with SHA-1 (XP SP1 knows no SHA-2), valid 2000 to 2049 (a Pi has no clock that keeps time while off).

## State

Written 2026-12-17. The catalog format and the signing are the ones the cards use and are verified there. The
second root has not yet been through an install: that GUI setup adds it and that a package signed with it
verifies on the target is still to be confirmed.
