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
  if (!/^[6-9]\d{9}$/.test(phone)) {
    return res.status(400).json({ ok: false, error: 'Enter a valid 10-digit Indian mobile number.' });
  }

  const apiKey = String(process.env.FAST2SMS_API_KEY || '').trim().replace(/^["']|["']$/g, '');
  if (!apiKey) {
    return res.status(503).json({
      ok: false,
      code: 'MISSING_API_KEY',
      error: 'FAST2SMS_API_KEY is missing in Vercel Production Environment Variables.'
    });
  }

  const secret = getSigningSecret();
  const otp = String(crypto.randomInt(1000, 10000));
  const expiresAt = Date.now() + 5 * 60 * 1000;
  const sig = crypto
    .createHmac('sha256', secret)
    .update(`${phone}:${otp}:${expiresAt}`)
    .digest('hex');
  const token = `${expiresAt}.${sig}`;

  const smsText = `OrthoSense ACL verification code: ${otp}. Valid for 5 minutes.`;

  try {
    const f2sRes = await fetch('https://www.fast2sms.com/dev/bulkV2', {
      method: 'POST',
      headers: {
        authorization: apiKey,
        'Content-Type': 'application/json',
        accept: 'application/json'
      },
      body: JSON.stringify({
        route: 'q',
        language: 'english',
        flash: 0,
        message: smsText,
        numbers: phone
      })
    });

    const rawText = await f2sRes.text();
    let f2sData = {};
    try {
      f2sData = JSON.parse(rawText);
    } catch {
      f2sData = { message: rawText.slice(0, 180) };
    }

    if (!f2sRes.ok || f2sData.return !== true) {
      const errMsg = Array.isArray(f2sData.message)
        ? f2sData.message.join(' ')
        : String(f2sData.message || `HTTP ${f2sRes.status}`);
      return res.status(502).json({
        ok: false,
        code: f2sData.status_code || f2sRes.status,
        error: `Fast2SMS (${f2sData.status_code || f2sRes.status}): ${errMsg}`
      });
    }

    return res.status(200).json({
      ok: true,
      token,
      expiresAt,
      requestId: f2sData.request_id || null,
      gatewayMessage: Array.isArray(f2sData.message)
        ? f2sData.message.join(' ')
        : String(f2sData.message || 'Queued by Fast2SMS')
    });
  } catch (err) {
    return res.status(502).json({
      ok: false,
      error: `Network error reaching Fast2SMS: ${err.message}`
    });
  }
}
