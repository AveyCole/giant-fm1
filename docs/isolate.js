self.addEventListener('install',e=>e.waitUntil(self.skipWaiting()))
self.addEventListener('activate',e=>e.waitUntil(self.clients.claim()))
self.addEventListener('fetch',e=>{
 const r=e.request;if(!['document','worker','sharedworker'].includes(r.destination))return
 if(new URL(r.url).origin!==location.origin||!r.url.startsWith(self.registration.scope)||r.method!=='GET')return
 e.respondWith(fetch(r).then(res=>{
  if(!res.ok||res.status===206)return res
  const headers=new Headers(res.headers)
  headers.set('Cross-Origin-Opener-Policy','same-origin')
  headers.set('Cross-Origin-Embedder-Policy','require-corp')
  return new Response(res.body,{status:res.status,statusText:res.statusText,headers})
 }))
})

