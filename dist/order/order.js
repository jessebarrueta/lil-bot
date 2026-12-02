// This is a real email draft, not a submitted order or an on-site waitlist.
const request = document.getElementById('request-order');
request?.addEventListener('click', () => {
  document.getElementById('email-fallback').hidden = false;
});
