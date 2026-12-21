'use strict';
const fs = require('node:fs');
const assert = require('node:assert/strict');

// Read the species headers, skipping the large variable-length model payloads.
function models(file) {
  const fd = fs.openSync(file, 'r');
  try {
    const size = fs.fstatSync(fd).size;
    function bytes(pos, n) {
      assert(pos >= 0 && pos + n <= size, 'Truncated roster pack');
      const buf = Buffer.alloc(n);
      assert.equal(fs.readSync(fd, buf, 0, n, pos), n);
      return buf;
    }
    const u32 = pos => bytes(pos, 4).readUInt32BE(0);
    const align = x => Math.ceil(x / 4) * 4;
    const header = bytes(0, 16);
    assert.equal(header.toString('ascii', 0, 4), 'CPKM', 'Expected a Pokémon roster pack');
    assert.equal(header.readUInt32BE(4), 2, 'Expected the 11g roster format');
    const count = header.readUInt32BE(8);
    const dex = new Map();
    let p = 16;
    for (let c = 0; c < count; c++) {
      const tag = bytes(p, 4).toString('ascii'), len = u32(p + 4);
      p += 8;
      assert(p + len <= size, 'Roster chunk extends past the end of the file');
      if (tag === 'SPEC') {
        let q = p + 4;
        for (let i = 0, n = u32(p); i < n; i++) {
          const row = bytes(q, 8 + 0x11c);
          const id = row.readUInt16BE(0), national = row.readUInt16BE(8 + 0x12);
          q = align(q + row.length + 2 * row.readUInt16BE(4));
          for (let j = 0; j < 6; j++) q = align(q + 4 + u32(q));
          assert(q <= p + len, 'Truncated roster entry');
          assert(!dex.has(id), 'Duplicate roster slot ' + id);
          dex.set(id, {national, types: [row[8 + 0x30], row[8 + 0x31]], level: row[8 + 0xba]});
        }
        assert.equal(q, p + len);
      }
      p = align(p + len);
    }
    assert(dex.size, 'Missing species table');
    return dex;
  } finally {
    fs.closeSync(fd);
  }
}
module.exports = {models};
