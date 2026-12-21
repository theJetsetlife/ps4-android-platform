# Product 36 desktop replay

For a clean Product 35 reference use platform commit
`2916e39b95daff9302d7e8c53972350dbbd62358`. For Product 36 use this
checkout throughout. Keep both checkouts outside AOSP.

1. Follow the [Product 35 guide](../product35/README.md) through the
   `apply.py "$top" --apply` command on a new client.
2. Before staging, run the following command once. The script checks
   the base commit, the staged Product 35 tree and the resulting tree.

   ```bash
   "$PS4_PLATFORM/reproduce/product36/apply.sh" "$top"
   ```

3. Resume at Product 35's `stage.py` step. It copies this checkout's
   updated HDMI discovery and presentation sources. Use the same pinned
   Ruby inputs, ACK kernel, firmware, ART and graphics dependencies.
4. After the integrated build and before deployment, run the packed image check.

   ```bash
   python3 -B "$PS4_PLATFORM/reproduce/product36/verify.py" "$top/out-ps4"
   ```

The check reads framework-res from EROFS, verifies the ten launcher IDs
and ten displaced IDs are private and mapped by name, then repeats Product
35's HDMI, framework, SystemUI and installed launcher overlay checks.
Run `python3 -B -m unittest tools.tests.test_product36` from the platform
root for the resource failure cases and the host focus-policy test.

The Slim test needs an uninterrupted cold boot. Check the HDMI picture
before cycling display power, then test idle and wake. Leave Quickstep
enabled. Verify typing in setup and Chrome, focus in a taskbar popup,
launcher drawer, freeform resize and Recents. Check for a display reset,
GPU faults, service restarts and crash reports. The separate
[ARM64 Binder tests](../../tools/arm64_binder/README.md) do not change
the product ABI or the loader arguments.
