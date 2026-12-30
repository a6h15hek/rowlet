import crypto from 'node:crypto'; import {execFileSync} from 'node:child_process';
const {publicKey, privateKey} = crypto.generateKeyPairSync('ed25519'); const pub = publicKey.export({type:'spki',format:'der'}).subarray(12).toString('hex'); const sign = (m) => crypto.sign(null, Buffer.from(m), privateKey).toString('hex');
const msg = 'Rowlet says hello, boss'; const fw = Buffer.alloc(150000); for (let i = 0; i < fw.length; i++) fw[i] = (i * 73 + 19) & 255; const sha = crypto.createHash('sha256').update(fw).digest('hex');
console.log(execFileSync('build/test_update', [pub, sign(msg), msg, pub, sign(`rowlet-fw-v1\nversion=2\nsize=${fw.length}\nsha256=${sha}\n`)]).toString());
