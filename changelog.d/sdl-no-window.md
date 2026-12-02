**Added**

- SDL build: when no window can be made (`wayland not available`), the log says why as far as it can be told: the video
  drivers the runtime was built with, whether the Wayland socket is there and may be used (and where one is), and which of
  the libraries SDL loads for Wayland the device does not have.
