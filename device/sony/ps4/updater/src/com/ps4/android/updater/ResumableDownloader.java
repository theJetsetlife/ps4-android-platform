// SPDX-License-Identifier: Apache-2.0
package com.ps4.android.updater;

import java.io.BufferedInputStream;
import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.RandomAccessFile;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/**
 * Resumable HTTP/HTTPS OTA downloader with Range validation, mirror fallback
 * (including Google Drive public-file direct-download normalization and
 * Internet Archive redirect handling), SHA-256 verification, and A/B OTA
 * payload.bin ZIP offset extraction (including ZIP64).
 */
public final class ResumableDownloader {
    private static final Pattern GDRIVE_FILE_D =
            Pattern.compile("^https?://drive\\.google\\.com/file/d/([A-Za-z0-9_-]+)(?:/.*|\\?.*)?$");
    private static final Pattern GDRIVE_ID_PARAM =
            Pattern.compile("^https?://drive\\.google\\.com/(?:uc|open)\\?(?:.*&)?id=([A-Za-z0-9_-]+)(?:&.*)?$");

    public interface ProgressListener {
        void onDownloadProgress(long downloaded, long total);
    }

    /**
     * Normalize public Google Drive share/view URLs into the direct
     * drive.usercontent.google.com download endpoint with confirm=t so large
     * OTA ZIPs (>100 MiB) bypass the virus-scan HTML interstitial and support
     * HTTP Range resume. Non-Drive URLs are returned unchanged.
     */
    public static String normalizeDownloadUrl(String urlStr) {
        if (urlStr == null) return null;
        Matcher m = GDRIVE_FILE_D.matcher(urlStr);
        if (m.matches()) {
            return "https://drive.usercontent.google.com/download?id="
                    + m.group(1) + "&export=download&confirm=t";
        }
        m = GDRIVE_ID_PARAM.matcher(urlStr);
        if (m.matches()) {
            return "https://drive.usercontent.google.com/download?id="
                    + m.group(1) + "&export=download&confirm=t";
        }
        return urlStr;
    }

    public static final class PayloadInfo {
        public final long payloadOffset;
        public final long payloadSize;
        public final String[] headerKeyValuePairs;

        public PayloadInfo(long payloadOffset, long payloadSize, String[] headerKeyValuePairs) {
            this.payloadOffset = payloadOffset;
            this.payloadSize = payloadSize;
            this.headerKeyValuePairs = headerKeyValuePairs;
        }
    }

    public static String fetchText(String urlStr) throws IOException {
        HttpURLConnection conn = openWithRedirects(urlStr, -1);
        try {
            int code = conn.getResponseCode();
            if (code != HttpURLConnection.HTTP_OK) {
                throw new IOException("HTTP " + code + " fetching " + urlStr);
            }
            StringBuilder sb = new StringBuilder();
            try (BufferedReader br = new BufferedReader(
                    new InputStreamReader(conn.getInputStream(), StandardCharsets.UTF_8))) {
                char[] buf = new char[4096];
                int n;
                while ((n = br.read(buf)) > 0) {
                    sb.append(buf, 0, n);
                    if (sb.length() > 1024 * 1024) {
                        throw new IOException("Manifest exceeds 1 MiB limit");
                    }
                }
            }
            return sb.toString();
        } finally {
            conn.disconnect();
        }
    }

    public static void downloadWithFallback(List<String> urls, File dest,
            long expectedSize, String expectedSha256, AtomicBoolean pauseFlag,
            AtomicBoolean cancelFlag, ProgressListener listener) throws Exception {
        Exception lastErr = null;
        for (String url : urls) {
            if (cancelFlag.get()) {
                throw new IOException("Download cancelled");
            }
            try {
                downloadSingle(url, dest, expectedSize, pauseFlag, cancelFlag, listener);
                if (pauseFlag.get() || cancelFlag.get()) {
                    return;
                }
                if (expectedSize > 0 && dest.length() != expectedSize) {
                    throw new IOException("Size mismatch: got " + dest.length()
                            + ", expected " + expectedSize);
                }
                String actualSha = computeSha256(dest);
                if (expectedSha256 != null && !expectedSha256.isEmpty()
                        && !actualSha.equalsIgnoreCase(expectedSha256)) {
                    dest.delete();
                    throw new SecurityException("SHA-256 mismatch: expected "
                            + expectedSha256 + " got " + actualSha);
                }
                return;
            } catch (Exception e) {
                lastErr = e;
            }
        }
        throw lastErr != null ? lastErr : new IOException("All download mirrors failed");
    }

    private static void downloadSingle(String urlStr, File dest, long expectedSize,
            AtomicBoolean pauseFlag, AtomicBoolean cancelFlag, ProgressListener listener)
            throws IOException {
        File parent = dest.getParentFile();
        if (parent != null && !parent.exists()) {
            parent.mkdirs();
        }
        long existing = dest.exists() ? dest.length() : 0;
        if (expectedSize > 0 && existing > expectedSize) {
            dest.delete();
            existing = 0;
        }
        if (expectedSize > 0 && existing == expectedSize) {
            if (listener != null) listener.onDownloadProgress(existing, expectedSize);
            return;
        }

        HttpURLConnection conn = openWithRedirects(urlStr, existing);
        try {
            int code = conn.getResponseCode();
            String contentType = conn.getContentType();
            if (contentType != null
                    && contentType.toLowerCase(Locale.US).startsWith("text/html")) {
                throw new IOException("Unexpected text/html response from " + urlStr
                        + " (e.g. Google Drive quota/interstitial page); failing over");
            }
            if (existing > 0 && code == HttpURLConnection.HTTP_PARTIAL) {
                // Validate Content-Range starts at `existing`.
                String cr = conn.getHeaderField("Content-Range");
                if (cr == null || !cr.startsWith("bytes " + existing + "-")) {
                    throw new IOException("Invalid Content-Range header: " + cr);
                }
            } else if (code == HttpURLConnection.HTTP_OK) {
                // Server ignored Range or fresh download: restart from 0.
                existing = 0;
            } else {
                throw new IOException("HTTP " + code + " from " + urlStr);
            }

            long total = expectedSize > 0 ? expectedSize : (existing + conn.getContentLengthLong());
            try (InputStream in = new BufferedInputStream(conn.getInputStream());
                 RandomAccessFile raf = new RandomAccessFile(dest, "rw")) {
                raf.seek(existing);
                if (existing == 0) {
                    raf.setLength(0);
                }
                byte[] buf = new byte[65536];
                long done = existing;
                int n;
                while ((n = in.read(buf)) > 0) {
                    if (cancelFlag.get()) {
                        return;
                    }
                    raf.write(buf, 0, n);
                    done += n;
                    if (listener != null) {
                        listener.onDownloadProgress(done, total);
                    }
                    if (pauseFlag.get()) {
                        raf.getFD().sync();
                        return;
                    }
                }
                raf.getFD().sync();
            }
        } finally {
            conn.disconnect();
        }
    }

    private static HttpURLConnection openWithRedirects(String urlStr, long rangeStart)
            throws IOException {
        String current = normalizeDownloadUrl(urlStr);
        for (int hops = 0; hops < 8; hops++) {
            HttpURLConnection conn = (HttpURLConnection) new URL(current).openConnection();
            conn.setInstanceFollowRedirects(false);
            conn.setConnectTimeout(20000);
            conn.setReadTimeout(30000);
            conn.setRequestProperty("User-Agent", "PS4-Android-Updater/2.0");
            if (rangeStart > 0) {
                conn.setRequestProperty("Range", "bytes=" + rangeStart + "-");
            }
            int code = conn.getResponseCode();
            if (code == HttpURLConnection.HTTP_MOVED_PERM
                    || code == HttpURLConnection.HTTP_MOVED_TEMP
                    || code == 307 || code == 308) {
                String loc = conn.getHeaderField("Location");
                conn.disconnect();
                if (loc == null || loc.isEmpty()) {
                    throw new IOException("Redirect without Location header");
                }
                current = new URL(new URL(current), loc).toString();
                continue;
            }
            return conn;
        }
        throw new IOException("Too many HTTP redirects");
    }

    public static String computeSha256(File file) throws Exception {
        MessageDigest md = MessageDigest.getInstance("SHA-256");
        byte[] buf = new byte[65536];
        try (InputStream in = new FileInputStream(file)) {
            int n;
            while ((n = in.read(buf)) > 0) {
                md.update(buf, 0, n);
            }
        }
        byte[] dig = md.digest();
        StringBuilder sb = new StringBuilder(64);
        for (byte b : dig) {
            sb.append(String.format("%02x", b & 0xff));
        }
        return sb.toString();
    }

    /**
     * Extract uncompressed `payload.bin` offset/size and `payload_properties.txt`
     * from an AOSP A/B OTA package ZIP.
     */
    /** Puts the package's care_map.pb where update_verifier looks for it. */
    public static void stageCareMap(File zipFile, File otaDir) throws IOException {
        File dest = new File(otaDir, "care_map.pb");
        File tmp = new File(otaDir, "care_map.pb.tmp");
        if (dest.exists() && !dest.delete()) {
            throw new IOException("Cannot replace " + dest);
        }
        try (ZipFile zf = new ZipFile(zipFile)) {
            ZipEntry entry = zf.getEntry("care_map.pb");
            if (entry == null) {
                throw new IOException("OTA package missing care_map.pb");
            }
            try (InputStream in = zf.getInputStream(entry);
                    FileOutputStream out = new FileOutputStream(tmp)) {
                byte[] buf = new byte[8192];
                int n;
                while ((n = in.read(buf)) > 0) {
                    out.write(buf, 0, n);
                }
                out.getFD().sync();
            }
        }
        if (!tmp.setReadable(true, false) || !tmp.renameTo(dest)) {
            throw new IOException("Cannot write " + dest);
        }
    }

    public static PayloadInfo inspectOtaZip(File zipFile) throws IOException {
        List<String> props = new ArrayList<>();
        long payloadSize = -1;
        try (ZipFile zf = new ZipFile(zipFile)) {
            ZipEntry payloadEntry = zf.getEntry("payload.bin");
            if (payloadEntry == null) {
                throw new IOException("OTA package missing payload.bin");
            }
            if (payloadEntry.getMethod() != ZipEntry.STORED) {
                throw new IOException("payload.bin must be STORED uncompressed in OTA zip");
            }
            payloadSize = payloadEntry.getSize();

            ZipEntry propEntry = zf.getEntry("payload_properties.txt");
            if (propEntry == null) {
                throw new IOException("OTA package missing payload_properties.txt");
            }
            try (BufferedReader br = new BufferedReader(
                    new InputStreamReader(zf.getInputStream(propEntry), StandardCharsets.UTF_8))) {
                String line;
                while ((line = br.readLine()) != null) {
                    line = line.trim();
                    if (!line.isEmpty()) {
                        props.add(line);
                    }
                }
            }
        }

        long payloadOffset = findStoredEntryOffset(zipFile, "payload.bin");
        if (payloadOffset < 0 || payloadSize <= 0) {
            throw new IOException("Could not locate payload.bin data offset in OTA zip");
        }
        return new PayloadInfo(payloadOffset, payloadSize, props.toArray(new String[0]));
    }

    private static long findStoredEntryOffset(File file, String targetName) throws IOException {
        try (RandomAccessFile raf = new RandomAccessFile(file, "r")) {
            long pos = 0;
            long len = raf.length();
            byte[] hdr = new byte[30];
            while (pos + 30 <= len) {
                raf.seek(pos);
                raf.readFully(hdr);
                int sig = (hdr[0] & 0xff) | ((hdr[1] & 0xff) << 8)
                        | ((hdr[2] & 0xff) << 16) | ((hdr[3] & 0xff) << 24);
                if (sig != 0x04034b50) {
                    break;
                }
                int nameLen = (hdr[26] & 0xff) | ((hdr[27] & 0xff) << 8);
                int extraLen = (hdr[28] & 0xff) | ((hdr[29] & 0xff) << 8);
                long compSize = ((long) (hdr[18] & 0xff))
                        | (((long) (hdr[19] & 0xff)) << 8)
                        | (((long) (hdr[20] & 0xff)) << 16)
                        | (((long) (hdr[21] & 0xff)) << 24);
                byte[] nameBytes = new byte[nameLen];
                raf.readFully(nameBytes);
                String name = new String(nameBytes, StandardCharsets.UTF_8);
                long dataOffset = pos + 30L + nameLen + extraLen;
                if (targetName.equals(name)) {
                    return dataOffset;
                }
                if (compSize == 0xffffffffL && extraLen > 0) {
                    byte[] extra = new byte[extraLen];
                    raf.readFully(extra);
                    int off = 0;
                    while (off + 4 <= extraLen) {
                        int hdrId = (extra[off] & 0xff) | ((extra[off + 1] & 0xff) << 8);
                        int sz = (extra[off + 2] & 0xff) | ((extra[off + 3] & 0xff) << 8);
                        off += 4;
                        if (hdrId == 0x0001 && sz >= 16 && off + 16 <= extraLen) {
                            long zip64Comp = 0;
                            for (int b = 0; b < 8; b++) {
                                zip64Comp |= ((long) (extra[off + 8 + b] & 0xff)) << (8 * b);
                            }
                            compSize = zip64Comp;
                            break;
                        }
                        off += sz;
                    }
                }
                pos = dataOffset + compSize;
            }
        }
        return -1;
    }
}
