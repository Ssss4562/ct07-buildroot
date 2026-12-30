// Embedded only in keypad app mode. Keep original links and browser history.
if (window === top) addEventListener('DOMContentLoaded', () => {
  const style = document.createElement('style');
  style.textContent = `
    :focus { outline: 3px solid #f58b13 !important; outline-offset: -3px !important }
    input,textarea,[contenteditable=true] { font-size:16px!important; min-width:0!important }
  `;
  document.head.append(style);
  if (location.hostname !== '4pda.to') return;
  const forum = location.pathname.startsWith('/forum/');
  const query = new URLSearchParams(location.search);
  const section = query.has('showforum');
  if (query.has('showtopic') || (forum && !section && location.search)) return;
  const page = document.createElement('main');
  const seen = new Set();
  function link(label, href, tag) {
    const a = document.createElement('a');
    a.textContent = label;
    a.href = href;
    a.className = tag;
    page.append(a);
  }
  link('4PDA  /  ' + (forum ? 'Новости' : 'Форум') + '   [4]',
       forum ? '/' : '/forum/index.php', 'switch');
  const selector = forum ? '.board_forum_name a[href*="showforum="]' +
    (section ? ', .topic-title a, a[id^="tid-link-"], a[href*="showtopic="]' : '')
    : '.list-post-title a[href]';
  for (const a of document.querySelectorAll(selector)) {
    const label = a.textContent.trim().replace(/\s+/g, ' ');
    const id = a.href.match(/showtopic=\d+/)?.[0] || a.href;
    if (seen.has(id) || label.length < 2 || /^\d+$/.test(label) ||
        a.origin !== location.origin || !a.href.startsWith('https://')) continue;
    seen.add(id);
    link(label, a.href, 'row');
  }
  if (!seen.size) return;
  for (const a of document.querySelectorAll('.pagination a[href],.pagelink a[href],a[rel=next]')) {
    if (a.origin === location.origin && !seen.has(a.href)) {
      seen.add(a.href);
      link('Стр. ' + a.textContent.trim(), a.href, 'row');
    }
  }
  style.textContent += `
    html,html body,html body main {margin:0!important;padding:0!important;width:100%!important;
      min-width:0!important;height:auto!important;overflow:visible!important;background:#fff!important}
    main a.row, main a.switch {display:block!important;padding:7px!important;
      border-bottom:1px solid #c7d7e6!important;color:#0c385f!important;
      white-space:normal!important;overflow-wrap:anywhere;font:16px/1.25 sans-serif!important;
      text-decoration:none!important}
    main a.row:nth-child(odd){background:#edf4fa!important}
    main a.switch,main a.row:focus{background:#125d95!important;color:white!important}
  `;
  document.body.replaceChildren(page);
}, {once:true});
