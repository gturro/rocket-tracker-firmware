const createModule = require('./dist/display_simulator.js');

createModule().then(module => {
  function allocate(value) {
    const bytes = new TextEncoder().encode(value + '\0');
    const pointer = module._malloc(bytes.length);
    module.HEAPU8.set(bytes, pointer);
    return pointer;
  }

  const hashes = [];
  module._sim_init();
  for (let mode = 0; mode < 6; ++mode) {
    module._sim_select(mode);
    if (mode === 3 || mode === 4) module._sim_input(1, 1000);
    if (mode === 5) {
      const title = allocate('ALERT');
      const message = allocate('BACKEND RESTORED');
      const time = allocate('12:35');
      module._sim_push_notification(title, message, time, 1);
      module._free(title); module._free(message); module._free(time);
    }
    module._sim_tick(2000);
    hashes.push(module._sim_framebuffer_hash() >>> 0);
  }
  console.log(hashes.join('\n'));
}).catch(error => {
  console.error(error);
  process.exit(1);
});
