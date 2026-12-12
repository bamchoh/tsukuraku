**Changed**

- Remote display (VNC): a viewer from the network must encrypt (VeNCrypt X509Vnc: TLS with the device's certificate, the
  VNC password inside it), as TigerVNC Viewer does. Viewers without it (RealVNC Viewer, many phone apps) now work only on
  the device itself or through an SSH tunnel. System > Remote shows the certificate's pin-sha256 to compare with the viewer.
