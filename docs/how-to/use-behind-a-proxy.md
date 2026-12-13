# Use CodeOSX behind a TLS-inspecting proxy

Some company networks decrypt and re-encrypt HTTPS traffic. The proxy
presents its own certificate, signed by a company root certificate
authority (CA). CodeOSX accepts it only if the provider in use trusts
that CA. CodeOSX never skips the certificate check.

CodeOSX does not support HTTP proxies that must be configured
(`https_proxy`, `CONNECT`). It works only where the proxy intercepts
traffic transparently.

## With the Mac's TLS

Network.framework and SecureTransport use the Mac's trust settings. If
your company installed its root CA in the System keychain (managed Macs
usually have it), CodeOSX works as it is. Otherwise add the CA to
Keychain Access and mark it trusted for SSL, or ask your administrator.

Check with `/status` after a message: `system, TLS 1.3
(Network.framework)` means it worked.

In `auto` mode, an untrusted certificate (`certificate not trusted`)
makes CodeOSX switch to pqpipe for the session, if pqpipe is installed.
pqpipe will then refuse the proxy's certificate too, unless you also
set it up as below.

## With pqpipe

pqpipe does not read the keychain. Give it the proxy's CA certificate
in PEM format; CodeOSX passes its environment on to pqpipe:

```
$ export PQPIPE_CA_FILE=/path/to/company-root-ca.pem
$ export CODEOSX_TLS=pqpipe
```

To export the CA from Keychain Access, select it and use File > Export
Items with the "Privacy Enhanced Mail (.pem)" format.

pqpipe's guide [Trust a private CA or a corporate proxy](https://github.com/ClayGendron/pqpipe/blob/main/docs/how-to/trust-a-private-ca.md)
has the details, including which certificate types pqpipe accepts.

A proxy decrypts your traffic and, between it and the API, uses its own
TLS. Post-quantum key exchange from CodeOSX then covers only the path
to the proxy.
