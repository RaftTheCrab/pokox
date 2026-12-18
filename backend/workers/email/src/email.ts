import net from 'node:net';
import tls from 'node:tls';

export interface EmailConfig {
  senderEmail: string;
  senderName?: string;
  smtpHost: string;
  smtpPort: number;
  smtpUser: string;
  appPassword: string;
}

export interface SendEmailInput {
  to: string;
  toName?: string;
  subject: string;
  text: string;
  html?: string;
}

export type SmtpTransport = (config: EmailConfig, input: SendEmailInput) => Promise<{ accepted: boolean }>;

const DEFAULT_SMTP_HOST = 'smtp.gmail.com';
const DEFAULT_SMTP_PORT = 587;

/**
 * Loads Gmail SMTP configuration from environment variables.
 */
export function createEmailConfigFromEnv(env: Record<string, string | undefined> = process.env): EmailConfig {
  const smtpUser = env.GMAIL_SMTP_USER?.trim() ?? '';
  const appPassword = env.GMAIL_APP_PASSWORD?.replace(/\s+/g, '').trim() ?? '';
  if (!smtpUser || !appPassword) {
    throw new Error('missing_gmail_smtp_credentials');
  }

  return {
    senderEmail: env.GMAIL_SENDER_EMAIL?.trim() || smtpUser,
    senderName: env.GMAIL_SENDER_NAME?.trim() || 'PokoX',
    smtpHost: env.GMAIL_SMTP_HOST?.trim() || DEFAULT_SMTP_HOST,
    smtpPort: env.GMAIL_SMTP_PORT ? Number(env.GMAIL_SMTP_PORT) : DEFAULT_SMTP_PORT,
    smtpUser,
    appPassword,
  };
}

function escapeHtml(value: string): string {
  return value
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;');
}

function sanitizeHeader(value: string): string {
  return value.replace(/[\r\n]+/g, ' ').trim();
}

/**
 * Builds an OTP step-up verification email (IDN-03).
 */
export function buildOtpEmail(to: string, code: string, ttlMinutes = 10): SendEmailInput {
  const cleanCode = sanitizeHeader(code);
  return {
    to,
    subject: `Your PokoX verification code: ${cleanCode}`,
    text: `Your PokoX step-up verification code is ${cleanCode}. It expires in ${ttlMinutes} minutes. If you did not request this, secure your account immediately.`,
    html: `<p>Your PokoX step-up verification code is <strong>${escapeHtml(cleanCode)}</strong>.</p><p>This code expires in ${ttlMinutes} minutes.</p>`,
  };
}

/**
 * Builds a security alert email for suspicious login/velocity events (IDN-04).
 */
export function buildSecurityAlertEmail(to: string, summary: string, ipAddress: string): SendEmailInput {
  return {
    to,
    subject: 'PokoX Security Alert: New Sign-In Activity',
    text: `Security notice for your PokoX account: ${summary} (IP: ${ipAddress}). If this was not you, revoke your devices immediately.`,
    html: `<p>Security notice for your PokoX account:</p><p>${escapeHtml(summary)} (IP: <code>${escapeHtml(ipAddress)}</code>)</p>`,
  };
}

/**
 * Formats an RFC 5322 MIME message for SMTP relay delivery.
 */
export function formatSmtpMessage(fromEmail: string, fromName: string, input: SendEmailInput): string {
  const from = `${sanitizeHeader(fromName)} <${sanitizeHeader(fromEmail)}>`;
  const to = input.toName
    ? `${sanitizeHeader(input.toName)} <${sanitizeHeader(input.to)}>`
    : sanitizeHeader(input.to);
  const subject = sanitizeHeader(input.subject);

  const lines = [
    `From: ${from}`,
    `To: ${to}`,
    `Subject: ${subject}`,
    'MIME-Version: 1.0',
    'Content-Type: text/plain; charset=utf-8',
    '',
    input.text.replace(/\r?\n/g, '\r\n').replace(/^\./gm, '..'),
  ];
  return lines.join('\r\n');
}

/**
 * Sends an email over SMTP STARTTLS + AUTH LOGIN (smtp.gmail.com:587).
 */
export async function sendViaSmtpStartTls(config: EmailConfig, input: SendEmailInput): Promise<{ accepted: boolean }> {
  const host = config.smtpHost || DEFAULT_SMTP_HOST;
  const port = config.smtpPort || DEFAULT_SMTP_PORT;

  return new Promise((resolve, reject) => {
    let activeSocket: net.Socket | tls.TLSSocket = net.connect({ host, port });
    let buffer = '';
    let step = 0;

    const cleanup = (err?: Error) => {
      activeSocket.removeAllListeners();
      activeSocket.destroy();
      if (err) reject(err);
    };

    const sendCmd = (cmd: string) => {
      activeSocket.write(`${cmd}\r\n`);
    };

    const attachHandlers = (sock: net.Socket | tls.TLSSocket) => {
      sock.setTimeout(10_000);
      sock.on('timeout', () => cleanup(new Error('smtp_timeout')));
      sock.on('error', (err) => cleanup(err));
      sock.on('data', (chunk) => {
        buffer += chunk.toString('utf8');
        const lines = buffer.split('\r\n');
        buffer = lines.pop() ?? '';

        for (const line of lines) {
          if (!line || (line.length >= 4 && line[3] === '-')) {
            continue;
          }
          const code = Number(line.slice(0, 3));
          if (!Number.isFinite(code) || code >= 400) {
            cleanup(new Error(`smtp_error_${line}`));
            return;
          }

          if (step === 0 && code === 220) {
            step = 1;
            sendCmd('EHLO pokox.dpdns.org');
          } else if (step === 1 && code === 250) {
            step = 2;
            sendCmd('STARTTLS');
          } else if (step === 2 && code === 220) {
            step = 3;
            sock.removeAllListeners();
            const tlsSock = tls.connect({ socket: sock, servername: host }, () => {
              activeSocket = tlsSock;
              attachHandlers(tlsSock);
              sendCmd('EHLO pokox.dpdns.org');
            });
            tlsSock.on('error', (err) => cleanup(err));
            return;
          } else if (step === 3 && code === 250) {
            step = 4;
            sendCmd('AUTH LOGIN');
          } else if (step === 4 && code === 334) {
            step = 5;
            sendCmd(Buffer.from(config.smtpUser, 'utf8').toString('base64'));
          } else if (step === 5 && code === 334) {
            step = 6;
            sendCmd(Buffer.from(config.appPassword, 'utf8').toString('base64'));
          } else if (step === 6 && code === 235) {
            step = 7;
            sendCmd(`MAIL FROM:<${sanitizeHeader(config.senderEmail)}>`);
          } else if (step === 7 && code === 250) {
            step = 8;
            sendCmd(`RCPT TO:<${sanitizeHeader(input.to)}>`);
          } else if (step === 8 && code === 250) {
            step = 9;
            sendCmd('DATA');
          } else if (step === 9 && code === 354) {
            step = 10;
            const mime = formatSmtpMessage(config.senderEmail, config.senderName || 'PokoX', input);
            activeSocket.write(`${mime}\r\n.\r\n`);
          } else if (step === 10 && code === 250) {
            step = 11;
            sendCmd('QUIT');
            cleanup();
            resolve({ accepted: true });
            return;
          }
        }
      });
    };

    attachHandlers(activeSocket);
  });
}

/**
 * PokoX transactional email client backed by Gmail SMTP + Cloudflare Email Routing.
 */
export class PokoEmailClient {
  private readonly config: EmailConfig;
  private readonly transport: SmtpTransport;

  constructor(config: EmailConfig, transport: SmtpTransport = sendViaSmtpStartTls) {
    if (!config.smtpUser.trim() || !config.appPassword.trim()) {
      throw new Error('missing_gmail_smtp_credentials');
    }
    this.config = config;
    this.transport = transport;
  }

  async send(input: SendEmailInput): Promise<{ accepted: boolean }> {
    if (!input.to.includes('@')) {
      throw new Error('invalid_recipient_email');
    }
    return this.transport(this.config, input);
  }

  async sendOtp(to: string, code: string, ttlMinutes = 10): Promise<{ accepted: boolean }> {
    return this.send(buildOtpEmail(to, code, ttlMinutes));
  }

  async sendSecurityAlert(to: string, summary: string, ipAddress: string): Promise<{ accepted: boolean }> {
    return this.send(buildSecurityAlertEmail(to, summary, ipAddress));
  }
}
