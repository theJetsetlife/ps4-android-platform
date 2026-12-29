// SPDX-License-Identifier: Apache-2.0
package com.ps4.android.updater;

import android.os.Build;
import android.util.Base64;
import java.nio.charset.StandardCharsets;
import java.security.KeyFactory;
import java.security.PublicKey;
import java.security.Signature;
import java.security.spec.X509EncodedKeySpec;
import java.util.ArrayList;
import java.util.List;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/**
 * Signed release manifest parser and validator.
 *
 * External OTA hosting (including Internet Archive) is treated as completely
 * untrusted storage. Authenticity is enforced independently via:
 *   1. Cryptographic signature over the canonical payload JSON (RSA/ECDSA).
 *   2. Device/product/ABI compatibility checks.
 *   3. Build UTC timestamp downgrade protection.
 *   4. Monotonic manifest sequence replay protection.
 *   5. SHA-256 package verification + update_engine payload signature verification.
 */
public final class OtaManifest {
    public static final class PackageSpec {
        public final boolean incremental;
        public final String sourceFingerprint;
        public final String filename;
        public final long sizeBytes;
        public final String sha256;
        public final List<String> urls;

        public PackageSpec(boolean incremental, String sourceFingerprint, String filename,
                long sizeBytes, String sha256, List<String> urls) {
            this.incremental = incremental;
            this.sourceFingerprint = sourceFingerprint;
            this.filename = filename;
            this.sizeBytes = sizeBytes;
            this.sha256 = sha256;
            this.urls = urls;
        }
    }

    public static final class LoaderPayloadSpec {
        public final String filename;
        public final long sizeBytes;
        public final String sha256;
        public final List<String> urls;
        public final String internalPath;

        public LoaderPayloadSpec(String filename, long sizeBytes, String sha256,
                List<String> urls, String internalPath) {
            this.filename = filename;
            this.sizeBytes = sizeBytes;
            this.sha256 = sha256;
            this.urls = urls;
            this.internalPath = internalPath;
        }
    }

    public final int schemaVersion;
    public final String channel;
    public final long sequence;
    public final String releaseVersion;
    public final String buildDisplay;
    public final String buildFingerprint;
    public final long buildUtc;
    public final String securityPatch;
    public final String device;
    public final String product;
    public final String abi;
    public final String releaseNotes;
    public final PackageSpec fullPackage;
    public final List<PackageSpec> incrementalPackages;
    public final LoaderPayloadSpec loaderPayload;

    private OtaManifest(int schemaVersion, String channel, long sequence,
            String releaseVersion, String buildDisplay, String buildFingerprint,
            long buildUtc, String securityPatch, String device, String product,
            String abi, String releaseNotes, PackageSpec fullPackage,
            List<PackageSpec> incrementalPackages, LoaderPayloadSpec loaderPayload) {
        this.schemaVersion = schemaVersion;
        this.channel = channel;
        this.sequence = sequence;
        this.releaseVersion = releaseVersion;
        this.buildDisplay = buildDisplay;
        this.buildFingerprint = buildFingerprint;
        this.buildUtc = buildUtc;
        this.securityPatch = securityPatch;
        this.device = device;
        this.product = product;
        this.abi = abi;
        this.releaseNotes = releaseNotes;
        this.fullPackage = fullPackage;
        this.incrementalPackages = incrementalPackages;
        this.loaderPayload = loaderPayload;
    }

    public static OtaManifest parseAndVerify(String envelopeJson, String pubkeyPem,
            long minSequence, boolean allowUnsignedDev) throws Exception {
        JSONObject env = new JSONObject(envelopeJson);
        String payloadStr = env.getString("payload");
        String sigAlg = env.optString("signature_alg", "SHA256withRSA");
        String sigB64 = env.optString("signature_b64", "");

        if (pubkeyPem != null && !pubkeyPem.trim().isEmpty()) {
            if (sigB64.isEmpty()) {
                throw new SecurityException("Manifest is missing cryptographic signature");
            }
            if (!verifySignature(payloadStr.getBytes(StandardCharsets.UTF_8),
                    Base64.decode(sigB64, Base64.DEFAULT), pubkeyPem, sigAlg)) {
                throw new SecurityException("Manifest cryptographic signature verification failed");
            }
        } else if (!allowUnsignedDev) {
            throw new SecurityException("No trusted OTA manifest public key configured");
        }

        JSONObject p = new JSONObject(payloadStr);
        int schema = p.getInt("schema_version");
        if (schema != 1) {
            throw new IllegalArgumentException("Unsupported manifest schema version: " + schema);
        }
        long sequence = p.getLong("sequence");
        if (sequence < minSequence) {
            throw new SecurityException("Manifest replay rejected (sequence " + sequence
                    + " < minimum " + minSequence + ")");
        }

        String device = p.getString("device");
        String product = p.getString("product");
        String abi = p.optString("abi", "x86_64");
        if (!Build.DEVICE.equals(device)) {
            throw new SecurityException("Incompatible device: manifest=" + device
                    + " current=" + Build.DEVICE);
        }
        if (!Build.PRODUCT.equals(product)) {
            throw new SecurityException("Incompatible product: manifest=" + product
                    + " current=" + Build.PRODUCT);
        }
        boolean abiOk = false;
        for (String supported : Build.SUPPORTED_ABIS) {
            if (abi.equals(supported)) {
                abiOk = true;
                break;
            }
        }
        if (!abiOk) {
            throw new SecurityException("Incompatible ABI: " + abi);
        }

        long buildUtc = p.getLong("build_utc");
        long currentUtc = Build.TIME / 1000L;
        if (buildUtc < currentUtc) {
            throw new SecurityException("Downgrade rejected (manifest build_utc=" + buildUtc
                    + " < current=" + currentUtc + ")");
        }

        PackageSpec full = parsePkg(p.getJSONObject("full_package"), false);
        List<PackageSpec> incs = new ArrayList<>();
        JSONArray incArr = p.optJSONArray("incremental_packages");
        if (incArr != null) {
            for (int i = 0; i < incArr.length(); i++) {
                incs.add(parsePkg(incArr.getJSONObject(i), true));
            }
        }
        LoaderPayloadSpec loader = null;
        JSONObject loaderObj = p.optJSONObject("loader_payload");
        if (loaderObj != null) {
            PackageSpec lp = parsePkg(loaderObj, false);
            String internalPath = loaderObj.optString("internal_path",
                    "/data/nexHEN/payloads/googlebook-loader.elf");
            if (!internalPath.startsWith("/")) {
                throw new JSONException("Invalid loader_payload internal_path: " + internalPath);
            }
            loader = new LoaderPayloadSpec(lp.filename, lp.sizeBytes, lp.sha256,
                    lp.urls, internalPath);
        }

        return new OtaManifest(
                schema,
                p.getString("channel"),
                sequence,
                p.getString("release_version"),
                p.getString("build_display"),
                p.getString("build_fingerprint"),
                buildUtc,
                p.optString("security_patch", ""),
                device,
                product,
                abi,
                p.optString("release_notes", ""),
                full,
                incs,
                loader);
    }

    public boolean isNewerThanInstalled() {
        long currentUtc = Build.TIME / 1000L;
        return buildUtc > currentUtc && !Build.FINGERPRINT.equals(buildFingerprint);
    }

    public PackageSpec selectBestPackage() {
        for (PackageSpec inc : incrementalPackages) {
            if (Build.FINGERPRINT.equals(inc.sourceFingerprint)) {
                return inc;
            }
        }
        return fullPackage;
    }

    private static PackageSpec parsePkg(JSONObject o, boolean incremental) throws JSONException {
        List<String> urls = new ArrayList<>();
        JSONArray urlArr = o.getJSONArray("urls");
        for (int i = 0; i < urlArr.length(); i++) {
            String u = urlArr.getString(i);
            if (u.startsWith("https://") || u.startsWith("http://")) {
                urls.add(u);
            }
        }
        if (urls.isEmpty()) {
            throw new JSONException("Package has no valid HTTP/HTTPS URLs");
        }
        String sha = o.getString("sha256").toLowerCase();
        if (sha.length() != 64) {
            throw new JSONException("Invalid SHA-256 checksum length");
        }
        return new PackageSpec(
                incremental,
                o.optString("source_fingerprint", ""),
                o.getString("filename"),
                o.getLong("size_bytes"),
                sha,
                urls);
    }

    private static boolean verifySignature(byte[] data, byte[] sigBytes,
            String pem, String alg) throws Exception {
        String clean = pem
                .replace("-----BEGIN PUBLIC KEY-----", "")
                .replace("-----END PUBLIC KEY-----", "")
                .replaceAll("\\s+", "");
        byte[] der = Base64.decode(clean, Base64.DEFAULT);
        String keyType = alg.contains("ECDSA") ? "EC" : "RSA";
        PublicKey key = KeyFactory.getInstance(keyType).generatePublic(new X509EncodedKeySpec(der));
        Signature sig = Signature.getInstance(alg);
        sig.initVerify(key);
        sig.update(data);
        return sig.verify(sigBytes);
    }
}
