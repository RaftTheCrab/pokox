import assert from 'node:assert/strict';
import test from 'node:test';
import {
  buildOtpEmail,
  buildSecurityAlertEmail,
  createEmailConfigFromEnv,
  formatSmtpMessage,
  PokoEmailClient,
  type EmailConfig,
  type SendEmailInput,
} from '../src/email.ts';

test('createEmailConfigFromEnv loads Gmail SMTP credentials and strips app password spaces', () => {
  const cfg = createEmailConfigFromEnv({
    GMAIL_SMTP_USER: 'pokox.commercial@gmail.com',
    GMAIL_APP_PASSWORD: 'abcd efgh ijkl mnop',
    GMAIL_SENDER_EMAIL: 'support@pokox.dpdns.org',
  });
  assert.equal(cfg.smtpHost, 'smtp.gmail.com');
  assert.equal(cfg.smtpPort, 587);
  assert.equal(cfg.smtpUser, 'pokox.commercial@gmail.com');
  assert.equal(cfg.appPassword, 'abcdefghijklmnop');
  assert.equal(cfg.senderEmail, 'support@pokox.dpdns.org');

  assert.throws(() => createEmailConfigFromEnv({}), /missing_gmail_smtp_credentials/);
});

test('buildOtpEmail and buildSecurityAlertEmail escape HTML and sanitize headers', () => {
  const otp = buildOtpEmail('player@example.com', '482910\r\nBcc: evil@example.com', 5);
  assert.equal(otp.subject, 'Your PokoX verification code: 482910 Bcc: evil@example.com');
  assert.ok(otp.html?.includes('<strong>482910 Bcc: evil@example.com</strong>'));

  const alert = buildSecurityAlertEmail('player@example.com', 'Impossible travel <script>', '198.51.100.1');
  assert.ok(alert.html?.includes('&lt;script&gt;'));
  assert.ok(!alert.html?.includes('<script>'));
});

test('formatSmtpMessage dot-stuffs leading periods and uses CRLF', () => {
  const raw = formatSmtpMessage('support@pokox.dpdns.org', 'PokoX', {
    to: 'user@example.com',
    subject: 'Hello',
    text: 'Line 1\n.Hidden dot',
  });
  assert.ok(raw.includes('From: PokoX <support@pokox.dpdns.org>\r\n'));
  assert.ok(raw.includes('Line 1\r\n..Hidden dot'));
});

test('PokoEmailClient validates recipient and delegates to SMTP transport', async () => {
  const sent: Array<{ cfg: EmailConfig; input: SendEmailInput }> = [];
  const mockTransport = async (cfg: EmailConfig, input: SendEmailInput) => {
    sent.push({ cfg, input });
    return { accepted: true };
  };

  const client = new PokoEmailClient(
    {
      senderEmail: 'support@pokox.dpdns.org',
      smtpHost: 'smtp.gmail.com',
      smtpPort: 587,
      smtpUser: 'pokox.commercial@gmail.com',
      appPassword: 'abcdefghijklmnop',
    },
    mockTransport,
  );
  const res = await client.sendOtp('player@example.com', '123456');
  assert.deepEqual(res, { accepted: true });
  assert.equal(sent.length, 1);
  assert.equal(sent[0].input.subject, 'Your PokoX verification code: 123456');

  await assert.rejects(() => client.sendOtp('not-an-email', '123456'), /invalid_recipient_email/);
});
