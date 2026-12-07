const form = document.querySelector('#quad-interest-form');

if (form) {
  const emailInput = form.querySelector('[name="email"]');
  const websiteInput = form.querySelector('[name="website"]');
  const submitButton = form.querySelector('button[type="submit"]');
  const status = document.querySelector('#interest-status');
  // The amp family also lives under /lil-bot/ on enormousbrain.com.
  // Resolving from this module preserves that prefix without a separate config.
  const endpoint = new URL('../api/quad-interest', import.meta.url);
  let pending = false;

  function showStatus(message, state = '') {
    status.textContent = message;
    status.dataset.state = state;
  }

  emailInput.addEventListener('input', () => {
    if (pending) return;
    emailInput.removeAttribute('aria-invalid');
    showStatus('');
  });

  form.addEventListener('submit', async (event) => {
    event.preventDefault();
    if (pending) return;

    emailInput.value = emailInput.value.trim();
    if (!emailInput.checkValidity()) {
      emailInput.setAttribute('aria-invalid', 'true');
      showStatus('Enter a valid email address so I can reach you.', 'error');
      emailInput.focus();
      return;
    }

    const body = {
      email: emailInput.value,
      website: websiteInput.value,
      consent: true,
    };
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(), 20000);
    pending = true;
    emailInput.removeAttribute('aria-invalid');
    emailInput.readOnly = true;
    submitButton.disabled = true;
    submitButton.textContent = 'Saving…';
    form.setAttribute('aria-busy', 'true');
    showStatus('Saving your interest…');

    try {
      const response = await fetch(endpoint, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json', Accept: 'application/json' },
        credentials: 'same-origin',
        redirect: 'error',
        body: JSON.stringify(body),
        signal: controller.signal,
      });
      let result;
      try { result = await response.json(); } catch { result = null; }

      if (response.ok && result?.ok === true) {
        emailInput.value = '';
        showStatus('Thanks — your interest is saved. If QUAD becomes available to buy, I’ll let you know.', 'success');
      } else if (response.status === 400 || response.status === 422) {
        emailInput.setAttribute('aria-invalid', 'true');
        showStatus('Check your email address and try again.', 'error');
      } else if (response.status === 429) {
        showStatus('Please wait a little before trying again.', 'error');
      } else {
        showStatus('I couldn’t confirm your signup. Please try again in a moment.', 'error');
      }
    } catch {
      showStatus('I couldn’t confirm your signup. Check your connection and try again.', 'error');
    } finally {
      clearTimeout(timeout);
      pending = false;
      emailInput.readOnly = false;
      submitButton.disabled = false;
      submitButton.textContent = 'Express interest';
      form.removeAttribute('aria-busy');
    }
  });

  submitButton.disabled = false;
}
