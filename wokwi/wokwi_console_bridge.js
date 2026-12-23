let lastPkt = "";
setInterval(() => {
  const m = document.body.innerText.match(/\{"thigh":[-0-9.]+,"shank":[-0-9.]+,"knee":[-0-9.]+[^\n\r}]*\}/g);
  if (m && m.length > 0 && window.opener) {
    const latest = m[m.length - 1];
    if (latest !== lastPkt) {
      lastPkt = latest;
      window.opener.postMessage(latest, "*");
    }
  }
}, 40);
console.log("LIVE LINK V4 ACTIVE: Wokwi Dual-IMU + Valgus + Hold + RX Echo streaming to OrthoSense ACL UI!");
