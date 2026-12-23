import crypto from 'node:crypto';

function getSigningSecret() {
  return String(process.env.OTP_SECRET || process.env.FAST2SMS_API_KEY || '').trim();
}

export default async function handler(req, res) {
  res.setHeader('Cache-Control', 'no-store');
  if (req.method === 'OPTIONS') return res.status(200).end();
  if (req.method !== 'POST') {
    return res.status(405).json({ ok: false, error: 'Method not allowed. Use POST.' });
  }

  let body = req.body;
  if (typeof body === 'string') {
    try {
      body = JSON.parse(body);
    } catch {
      return res.status(400).json({ ok: false, error: 'Invalid JSON request body.' });
    }
  }
  body = body || {};

  const phone = String(body.phone || '').replace(/\D/g, '').slice(-10);
  const otp = String(body.otp || '').trim();
  const token = String(body.token || '').trim();

  if (!/^[6-9]\d{9}$/.test(phone) || !/^\d{4}$/.test(otp) || !token.includes('.')) {
    return res.status(400).json({ ok: false, error: 'Invalid phone number, 4-digit OTP, or session token.' });
  }

  const secret = getSigningSecret();
  if (!secret) {
    return res.status(503).json({ ok: false, error: 'Server OTP secret is not configured.' });
  }

  const [expiresAtStr, receivedSig] = token.split('.');
  const expiresAt = Number(expiresAtStr);
  if (!expiresAt || Date.now() > expiresAt) {
    return res.status(400).json({ ok: false, error: 'OTP has expired. Please request a new OTP.' });
  }

  const expectedSig = crypto
    .createHmac('sha256', secret)
    .update(`${phone}:${otp}:${expiresAtStr}`)
    .digest('hex');

  const bufA = Buffer.from(String(receivedSig || ''), 'utf8');
  const bufB = Buffer.from(expectedSig, 'utf8');
  if (bufA.length !== bufB.length || !crypto.timingSafeEqual(bufA, bufB)) {
    return res.status(401).json({ ok: false, error: 'Incorrect OTP. Re-check the SMS or use the Backup PIN.' });
  }

  return res.status(200).json({ ok: true, verified: true });
}
