/*
 * Android NDK ld.lld linker script for Betaflight SITL parameter-group registry.
 * Mirrors mods/fpv-drone/vendor/libfpv/third_party/betaflight/src/platform/SIMULATOR/link/sitl.ld
 * using standard ELF ALIGN(4) instead of GNU ld's PE-specific BLOCK(DEFINED(...)) directive.
 */
SECTIONS {
  .pg_registry ALIGN(4) : SUBALIGN(4)
  {
    PROVIDE_HIDDEN (__pg_registry_start = .);
    PROVIDE_HIDDEN (___pg_registry_start = .);
    KEEP (*(.pg_registry))
    KEEP (*(SORT(.pg_registry.*)))
    PROVIDE_HIDDEN (__pg_registry_end = .);
    PROVIDE_HIDDEN (___pg_registry_end = .);

    PROVIDE_HIDDEN (__pg_resetdata_start = .);
    PROVIDE_HIDDEN (___pg_resetdata_start = .);
    KEEP (*(.pg_resetdata))
    PROVIDE_HIDDEN (__pg_resetdata_end = .);
    PROVIDE_HIDDEN (___pg_resetdata_end = .);
  }
}
INSERT AFTER .text;
