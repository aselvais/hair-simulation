// WebAssembly threads need the page to be "cross-origin isolated", which takes two response
// headers that GitHub Pages does not send. This service worker adds them to this folder's files.
self.addEventListener('install', () => self.skipWaiting());
self.addEventListener('activate', e => e.waitUntil(self.clients.claim()));
self.addEventListener('fetch', e => {
  const r = e.request;
  if (new URL(r.url).origin !== location.origin || (r.cache === 'only-if-cached' && r.mode !== 'same-origin')) return;
  e.respondWith(fetch(r).then(res => {
    if (res.type === 'opaqueredirect' || !res.status) return res;
    const h = new Headers(res.headers);
    h.set('Cross-Origin-Opener-Policy', 'same-origin');
    h.set('Cross-Origin-Embedder-Policy', 'require-corp');
    h.set('Cross-Origin-Resource-Policy', 'same-origin');
    const empty = res.status === 204 || res.status === 304;
    return new Response(empty ? null : res.body, {status: res.status, statusText: res.statusText, headers: h});
  }));
});
