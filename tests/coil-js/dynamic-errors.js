async function check() {
  try { await import('./fixtures/bad-syntax.mjs'); } catch (e) {
    console.log('syntax', e instanceof SyntaxError);
  }
  try { await import('./fixtures/bad-link.mjs'); } catch (e) {
    console.log('resolution', e instanceof SyntaxError);
  }
  try { await import('./fixtures/transitive.mjs'); } catch (e) {
    console.log('dependency', e instanceof SyntaxError);
  }
  const { value } = await import('./fixtures/valid.mjs');
  console.log(value);
}
check();
