# OCC Plug-In Bring-Up Template

This directory is a standalone starter kit for implementing an external **OpenCompute Core (OCC)** hardware provider without modifying the core loader.

## Steps

1. Copy this directory to your own repository.
2. Implement driver hooks in `plugin_template.c`:
   - Memory allocation (`malloc_dev`, `free_dev`) & DMA copies (`memcpy_h2d_async`, `memcpy_d2h_async`).
   - Executable loading (`module_load_payload`) accepting your native `format_tag` and/or `"occ.pir.v1"`.
   - Command submission (`launch_kernel`) and synchronization (`stream_synchronize`).
   - Optional library tables (`acquire_table`) and extensions (`query_extension`).
3. Update `manifest.template.json` with your `provider_id`, `library_path`, `payload_formats`, and extensions.
4. Validate your manifest against `schemas/provider-manifest.schema.json`.
5. Run the OCC conformance suite with `OCC_MANIFEST_DIRS` pointing to your manifest directory.
