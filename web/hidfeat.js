// Feature reports at the length the device declares. Over Bluetooth the controller's feature
// reports are 64 bytes (63 over USB and the Puck), and Windows refuses a buffer of another
// length ("Failed to write the feature report"). The pages build 63-byte commands; this pads
// (or cuts) them to the declared length, so the same pages work on every link.
(function () {
  if (typeof HIDDevice === "undefined" || HIDDevice.prototype.__sc26reFeat) return;
  const P = HIDDevice.prototype;
  P.__sc26reFeat = true;
  function declared(dev, id) {
    for (const c of dev.collections || [])
      for (const r of c.featureReports || [])
        if (r.reportId === id) {
          let bits = 0;
          for (const it of r.items || []) bits += it.reportSize * it.reportCount;
          return bits >> 3;
        }
    return 0;
  }
  const send = P.sendFeatureReport;
  P.sendFeatureReport = function (id, data) {
    const n = declared(this, id);
    let b = data instanceof Uint8Array ? data : new Uint8Array(data.buffer ? data.buffer : data);
    if (n && b.length !== n) {
      const c = new Uint8Array(n);
      c.set(b.subarray(0, n));
      b = c;
    }
    return send.call(this, id, b);
  };
})();
