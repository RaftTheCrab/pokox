import React from 'react';

function renderInline(text: string): React.ReactNode[] {
  const tokens: React.ReactNode[] = [];
  const pattern = /(\*\*[^*]+\*\*|`[^`]+`|\[[^\]]+\]\([^)]+\))/g;
  let lastIndex = 0;
  let match: RegExpExecArray | null;
  let key = 0;

  while ((match = pattern.exec(text)) !== null) {
    if (match.index > lastIndex) {
      tokens.push(text.slice(lastIndex, match.index));
    }
    const token = match[0];
    if (token.startsWith('**') && token.endsWith('**')) {
      tokens.push(
        <strong key={key++} style={{ color: 'var(--poko-text)', fontWeight: 700 }}>
          {token.slice(2, -2)}
        </strong>,
      );
    } else if (token.startsWith('`') && token.endsWith('`')) {
      tokens.push(
        <code
          key={key++}
          style={{
            background: 'var(--poko-surface-elevated)',
            border: '1px solid var(--poko-border)',
            borderRadius: 4,
            padding: '0.1rem 0.35rem',
            fontSize: '0.85em',
            color: 'var(--poko-text)',
            overflowWrap: 'anywhere',
            wordBreak: 'break-word',
          }}
        >
          {token.slice(1, -1)}
        </code>,
      );
    } else if (token.startsWith('[')) {
      const linkMatch = /^\[([^\]]+)\]\(([^)]+)\)$/.exec(token);
      if (linkMatch) {
        const [, label, href] = linkMatch;
        const safeHref = /^(https?:\/\/|mailto:|\/|#)/.test(href) ? href : '#';
        tokens.push(
          <a
            key={key++}
            href={safeHref}
            style={{ color: 'var(--poko-blue)', textDecoration: 'underline', overflowWrap: 'anywhere' }}
          >
            {label}
          </a>,
        );
      } else {
        tokens.push(token);
      }
    }
    lastIndex = pattern.lastIndex;
  }

  if (lastIndex < text.length) {
    tokens.push(text.slice(lastIndex));
  }
  return tokens;
}

export function MarkdownView({ content }: { content: string }) {
  const lines = content.replace(/\r\n/g, '\n').split('\n');
  const elements: React.ReactNode[] = [];
  let i = 0;
  let key = 0;

  while (i < lines.length) {
    const line = lines[i];
    const trimmed = line.trim();

    if (!trimmed) {
      i++;
      continue;
    }

    if (trimmed === '---' || trimmed === '***') {
      elements.push(
        <hr
          key={key++}
          style={{
            border: 'none',
            borderTop: '1px solid var(--poko-border)',
            margin: '1.25rem 0',
          }}
        />,
      );
      i++;
      continue;
    }

    const headingMatch = /^(#{1,4})\s+(.+)$/.exec(trimmed);
    if (headingMatch) {
      const level = headingMatch[1].length;
      const body = renderInline(headingMatch[2]);
      const sizes: Record<number, string> = {
        1: '1.5rem',
        2: '1.15rem',
        3: '1rem',
        4: '0.9375rem',
      };
      elements.push(
        <div
          key={key++}
          role="heading"
          aria-level={level}
          style={{
            fontSize: sizes[level],
            fontWeight: 700,
            color: 'var(--poko-text)',
            letterSpacing: level <= 2 ? '-0.015em' : undefined,
            marginTop: level === 1 ? 0 : '1.65rem',
            marginBottom: '0.65rem',
            paddingBottom: level === 2 ? '0.45rem' : undefined,
            borderBottom: level === 2 ? '1px solid var(--poko-border)' : undefined,
          }}
        >
          {body}
        </div>,
      );
      i++;
      continue;
    }

    if (trimmed.startsWith('>')) {
      const quoteLines: string[] = [];
      while (i < lines.length && lines[i].trim().startsWith('>')) {
        quoteLines.push(lines[i].trim().replace(/^>\s?/, ''));
        i++;
      }
      elements.push(
        <blockquote
          key={key++}
          style={{
            margin: '0.9rem 0',
            padding: '0.75rem 1rem',
            borderLeft: '3px solid var(--poko-blue)',
            background: 'var(--poko-surface-elevated)',
            borderRadius: '0 6px 6px 0',
            color: 'var(--poko-text-muted)',
            fontSize: '0.875rem',
            lineHeight: 1.6,
          }}
        >
          {renderInline(quoteLines.join(' '))}
        </blockquote>,
      );
      continue;
    }

    if (/^[-*]\s+/.test(trimmed)) {
      const items: string[] = [];
      while (i < lines.length && /^[-*]\s+/.test(lines[i].trim())) {
        items.push(lines[i].trim().replace(/^[-*]\s+/, ''));
        i++;
      }
      elements.push(
        <ul
          key={key++}
          style={{
            margin: '0.6rem 0 0.9rem',
            paddingLeft: '1.25rem',
            color: 'var(--poko-text-muted)',
            fontSize: '0.875rem',
            lineHeight: 1.65,
          }}
        >
          {items.map((item, idx) => (
            <li key={idx} style={{ marginBottom: '0.3rem' }}>
              {renderInline(item)}
            </li>
          ))}
        </ul>,
      );
      continue;
    }

    if (trimmed.startsWith('|')) {
      const tableLines: string[] = [];
      while (i < lines.length && lines[i].trim().startsWith('|')) {
        tableLines.push(lines[i].trim());
        i++;
      }
      const rows = tableLines
        .filter((r) => !/^\|[\s:-]+\|/.test(r))
        .map((r) =>
          r
            .split('|')
            .slice(1, -1)
            .map((cell) => cell.trim()),
        );
      if (rows.length > 0) {
        const [header, ...bodyRows] = rows;
        elements.push(
          <div key={key++} style={{ width: '100%', maxWidth: '100%', overflowX: 'auto', margin: '1rem 0', WebkitOverflowScrolling: 'touch' }}>
            <table style={{ width: '100%', minWidth: 0, borderCollapse: 'collapse', fontSize: '0.8125rem' }}>
              <thead>
                <tr>
                  {header.map((cell, idx) => (
                    <th
                      key={idx}
                      style={{
                        textAlign: 'left',
                        padding: '0.5rem 0.65rem',
                        borderBottom: '1px solid var(--poko-border)',
                        color: 'var(--poko-text)',
                      }}
                    >
                      {renderInline(cell)}
                    </th>
                  ))}
                </tr>
              </thead>
              <tbody>
                {bodyRows.map((row, rIdx) => (
                  <tr key={rIdx}>
                    {row.map((cell, cIdx) => (
                      <td
                        key={cIdx}
                        style={{
                          padding: '0.5rem 0.65rem',
                          borderBottom: '1px solid var(--poko-border)',
                          color: 'var(--poko-text-muted)',
                        }}
                      >
                        {renderInline(cell)}
                      </td>
                    ))}
                  </tr>
                ))}
              </tbody>
            </table>
          </div>,
        );
      }
      continue;
    }

    const paraLines: string[] = [];
    while (
      i < lines.length &&
      lines[i].trim() !== '' &&
      !/^(#{1,4}\s+|[-*]\s+|>\s?|---|\*\*\*|\|)/.test(lines[i].trim())
    ) {
      paraLines.push(lines[i].trim());
      i++;
    }
    elements.push(
      <p
        key={key++}
        style={{
          margin: '0 0 0.9rem',
          maxWidth: '72ch',
          fontSize: '0.9rem',
          lineHeight: 1.7,
          color: 'var(--poko-text-muted)',
        }}
      >
        {renderInline(paraLines.join(' '))}
      </p>,
    );
  }

  return <div>{elements}</div>;
}
