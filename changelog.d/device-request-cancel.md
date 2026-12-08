**Fixed**

- System > Addresses: after 10 s without an answer the page said "Not written: the driver did not answer." - but the
  request stayed with the driver, and the write could reach the device later (a long poll_ms, a slow device). Now the
  page takes a request back that the driver has not got to yet: it is never sent, and the page says "Not written: the
  driver did not get to it in time - nothing was sent.". A write that is already on its way is waited for; only if its
  answer never comes (the driver was replaced) the page says "No answer from the driver: the write may have reached the
  device - read the address to see." (review Q5A-7, #483).
