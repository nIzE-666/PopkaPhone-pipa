// PopkaTV MV3 Service Worker: выполняет запросы к локальному PopkaLink Host (127.0.0.1:47205)
// вне контекста страницы YouTube, обходя ограничения Chrome Private Network Access (PNA) / CORS.
const API = 'http://127.0.0.1:47205';

chrome.runtime.onMessage.addListener((msg, _sender, sendResponse) => {
  if (!msg || msg.type !== 'popkatv_post') return false;
  const path = typeof msg.path === 'string' && msg.path.startsWith('/') ? msg.path : '/cast';
  fetch(API + path, {
    method: 'POST',
    headers: {
      'Content-Type': 'application/json',
      'X-PopkaCast-Source': 'popkatv',
    },
    body: JSON.stringify(msg.payload || {}),
  })
    .then((res) => sendResponse({ ok: res.ok }))
    .catch(() => sendResponse({ ok: false }));
  return true; // асинхронный ответ sendResponse
});
