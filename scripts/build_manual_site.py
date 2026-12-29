#!/usr/bin/env python3
"""Build a clean, mobile-friendly static HTML page from MANUAL.md for GitHub Pages."""

from pathlib import Path
import re
import sys
import markdown


HTML_TEMPLATE = """<!DOCTYPE html>
<html lang="es">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>La radio de la abuela — Manual de instrucciones</title>
  <meta name="description" content="Manual rápido de instrucciones de La radio de la abuela.">
  <style>
    :root {{
      --bg: #f6f3ee;
      --surface: #ffffff;
      --text: #1f1f1f;
      --muted: #5a554f;
      --accent: #8a4b22;
      --accent-soft: #f5ebe1;
      --border: #e5ddd3;
      --code-bg: #f1ece5;
    }}

    * {{
      box-sizing: border-box;
    }}

    html {{
      -webkit-text-size-adjust: 100%;
    }}

    body {{
      margin: 0;
      padding: 20px 14px 40px;
      background: var(--bg);
      color: var(--text);
      font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, "Helvetica Neue", Arial, sans-serif;
      font-size: 17px;
      line-height: 1.65;
    }}

    main {{
      max-width: 740px;
      margin: 0 auto;
      background: var(--surface);
      border: 1px solid var(--border);
      border-radius: 16px;
      padding: 28px 24px 36px;
      box-shadow: 0 4px 20px rgba(45, 32, 18, 0.06);
    }}

    h1 {{
      margin: 0 0 6px;
      font-size: 1.9rem;
      line-height: 1.2;
      color: var(--accent);
      letter-spacing: -0.01em;
    }}

    h3 {{
      margin: 0 0 18px;
      font-size: 1.05rem;
      font-weight: 500;
      color: var(--muted);
    }}

    h2 {{
      margin: 28px 0 12px;
      font-size: 1.28rem;
      line-height: 1.3;
      color: var(--text);
      padding-bottom: 6px;
      border-bottom: 2px solid var(--accent-soft);
    }}

    hr {{
      border: 0;
      border-top: 1px solid var(--border);
      margin: 24px 0;
    }}

    p {{
      margin: 0 0 14px;
    }}

    ul, ol {{
      margin: 0 0 16px;
      padding-left: 1.35em;
    }}

    li {{
      margin-bottom: 8px;
    }}

    li > ul, li > ol {{
      margin-top: 8px;
      margin-bottom: 6px;
    }}

    strong {{
      color: #111111;
    }}

    code {{
      font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace;
      font-size: 0.92em;
      background: var(--code-bg);
      color: #2b1d12;
      padding: 2px 6px;
      border-radius: 6px;
      border: 1px solid var(--border);
      white-space: nowrap;
    }}

    blockquote {{
      margin: 16px 0;
      padding: 12px 16px;
      background: var(--accent-soft);
      border-left: 4px solid var(--accent);
      border-radius: 0 10px 10px 0;
      color: #3a2617;
    }}

    blockquote p:last-child {{
      margin-bottom: 0;
    }}

    a {{
      color: var(--accent);
      text-decoration: underline;
      text-underline-offset: 2px;
      word-break: break-word;
    }}

    table {{
      width: 100%;
      border-collapse: collapse;
      margin: 14px 0 18px;
      font-size: 0.96rem;
    }}

    th, td {{
      text-align: left;
      vertical-align: top;
      padding: 10px 12px;
      border: 1px solid var(--border);
    }}

    th {{
      background: var(--accent-soft);
      color: #3a2617;
      font-weight: 600;
    }}

    tbody tr:nth-child(even) {{
      background: #fcfaf7;
    }}

    footer {{
      max-width: 740px;
      margin: 16px auto 0;
      text-align: center;
      font-size: 0.85rem;
      color: var(--muted);
    }}

    @media (max-width: 600px) {{
      body {{
        padding: 10px 8px 28px;
        font-size: 16.5px;
      }}

      main {{
        padding: 20px 16px 26px;
        border-radius: 12px;
      }}

      h1 {{
        font-size: 1.65rem;
      }}

      table, thead, tbody, tr, td {{
        display: block;
        width: 100%;
      }}

      thead {{
        display: none;
      }}

      tbody tr {{
        border: 1px solid var(--border);
        border-radius: 10px;
        margin-bottom: 12px;
        padding: 10px 12px;
        background: #ffffff !important;
      }}

      td {{
        border: 0;
        padding: 6px 0;
      }}

      td + td {{
        border-top: 1px dashed var(--border);
      }}

      td::before {{
        content: attr(data-label);
        display: block;
        font-size: 0.8rem;
        font-weight: 600;
        text-transform: uppercase;
        letter-spacing: 0.03em;
        color: var(--accent);
        margin-bottom: 2px;
      }}
    }}

    @media print {{
      body {{
        background: #ffffff;
        padding: 0;
        font-size: 11pt;
      }}

      main {{
        max-width: none;
        border: 0;
        box-shadow: none;
        padding: 0;
      }}

      footer {{
        display: none;
      }}
    }}
  </style>
</head>
<body>
  <main>
{body}
  </main>
  <footer>La radio de la abuela · Manual de instrucciones</footer>
</body>
</html>
"""


def add_table_data_labels(html: str) -> str:
    """Inject data-label attributes on <td> cells using <th> column headers for mobile layout."""
    def _process_table(match: re.Match) -> str:
        table_html = match.group(0)
        headers = [
            re.sub(r"<[^>]+>", "", h).strip()
            for h in re.findall(r"<th[^>]*>(.*?)</th>", table_html, flags=re.S)
        ]
        if not headers:
            return table_html

        def _process_row(row_match: re.Match) -> str:
            row_html = row_match.group(0)
            if "<th" in row_html:
                return row_html
            idx = 0

            def _add_label(td_match: re.Match) -> str:
                nonlocal idx
                label = headers[idx] if idx < len(headers) else ""
                idx += 1
                escaped = label.replace("&", "&amp;").replace('"', "&quot;")
                return f'<td data-label="{escaped}"{td_match.group(1)}>'

            return re.sub(r"<td([^>]*)>", _add_label, row_html)

        return re.sub(r"<tr[^>]*>.*?</tr>", _process_row, table_html, flags=re.S)

    return re.sub(r"<table[^>]*>.*?</table>", _process_table, html, flags=re.S)


def main() -> int:
    root = Path(__file__).resolve().parent.parent
    src = root / "MANUAL.md"
    out_dir = Path(sys.argv[1]) if len(sys.argv) > 1 else root / "_site"
    out_dir.mkdir(parents=True, exist_ok=True)

    md_text = src.read_text(encoding="utf-8")
    body_html = markdown.markdown(
        md_text,
        extensions=["tables", "fenced_code", "sane_lists"],
    )
    body_html = add_table_data_labels(body_html)

    full_html = HTML_TEMPLATE.format(body=body_html)
    (out_dir / "index.html").write_text(full_html, encoding="utf-8")
    (out_dir / "MANUAL.html").write_text(full_html, encoding="utf-8")
    (out_dir / ".nojekyll").write_text("", encoding="utf-8")
    print(f"Generated {out_dir / 'index.html'} and {out_dir / 'MANUAL.html'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
