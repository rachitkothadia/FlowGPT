// Local responses inside the smoke-test partition. No network or real account.
const { readFileSync } = require('node:fs');

const chat = 'https://chatgpt.com';
const auth = 'https://auth.openai.com';
const html = body => new Response(body, { headers: { 'Content-Type': 'text/html; charset=utf-8' } });
const redirect = location => new Response(null, { status:303, headers:{ location } });

module.exports = fixturePath => async request => {
  const url = new URL(request.url);
  switch (url.href) {
    case chat + '/fixture-sign-in':
      return html('<a id="sign-in" href="https://auth.openai.com/fixture-continue">Continue to sign in</a>');
    case auth + '/fixture-continue':
      return html('<form method="post" action="/fixture-submit"><button id="continue" name="intent" value="login">Continue</button></form>');
    case auth + '/fixture-submit':
      if (request.method !== 'POST' || await request.text() !== 'intent=login') return new Response(null, {status:400});
      return redirect(auth + '/fixture-provider');
    case auth + '/fixture-provider':
      return html(`
        <button id="provider" onclick="window.open('', 'sign-in').location = '/fixture-popup'">Continue with provider</button>
        <a id="external" target="_blank" href="https://example.invalid/">External site</a>
        <script>
          addEventListener('message', event => {
            if (event.origin === location.origin && event.data === 'finished') location.href = '${chat}/fixture.html';
          });
        </script>`);
    case auth + '/fixture-popup':
      return html('<form method="post" action="/fixture-complete"><button id="confirm" name="intent" value="confirm">Continue</button></form>');
    case auth + '/fixture-complete':
      if (request.method !== 'POST' || await request.text() !== 'intent=confirm') return new Response(null, {status:400});
      return html("<script>opener.postMessage('finished', location.origin); window.close();</script>");
    case chat + '/fixture.html':
      return html(readFileSync(fixturePath, 'utf8') + `<script>
        button('Cancel dictation').onclick = () => {
          if (recorder?.state !== 'recording') return;
          recorder.onstop = null;
          recorder.stop();
          stream.getTracks().forEach(track => track.stop());
          button('Stop dictation').hidden = true;
          button('Cancel dictation').hidden = true;
        };
      </script>`);
    default:
      return new Response(null, {status:404});
  }
};
