package io.underlined.app;

import android.content.ClipData;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.ImageDecoder;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.MediaStore;
import android.util.Base64;
import androidx.core.content.FileProvider;
import androidx.core.view.WindowCompat;
import androidx.core.view.WindowInsetsCompat;

import com.google.mlkit.vision.common.InputImage;
import com.google.mlkit.vision.text.TextRecognition;
import com.google.mlkit.vision.text.TextRecognizer;
import com.google.mlkit.vision.text.chinese.ChineseTextRecognizerOptions;
import com.google.mlkit.vision.text.japanese.JapaneseTextRecognizerOptions;
import com.google.mlkit.vision.text.korean.KoreanTextRecognizerOptions;
import com.google.mlkit.vision.text.latin.TextRecognizerOptions;

import org.qtproject.qt.android.bindings.QtActivity;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public final class MainActivity extends QtActivity {
    private static final int PICK = 6011, CAMERA = 6012;
    private static final int OPEN_GLOSSARY = 6013, SAVE_GLOSSARY = 6014;
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private Runnable pending;
    private volatile boolean launchingLink;
    private boolean attached;
    private File photo;
    private Bitmap bitmap;
    private int generation;

    private static native void receivedInput(String text, int token, String preview, boolean external);
    private static native void receivedLink(String link);
    private static native void documentPicked(boolean saving, String uri);
    private static native void inputFailed(boolean camera);
    private static native void complete(long id, String text, byte[] jpeg);

    @Override public void onCreate(Bundle state) {
        // Keep untrusted extras out of Qt's command-line and environment handling.
        Intent launch = getIntent();
        setIntent(new Intent(Intent.ACTION_MAIN));
        if (state == null && (launch.getFlags() & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) == 0)
            queue(launch);
        if (state != null && state.getString("photo") != null)
            photo = new File(getCacheDir(), "camera/" + state.getString("photo"));
        super.onCreate(state);
        File[] old = new File(getCacheDir(), "camera").listFiles();
        if (old != null)
            for (File file : old)
                if (!file.equals(photo)) file.delete();
    }

    @Override protected void onSaveInstanceState(Bundle state) {
        if (photo != null) state.putString("photo", photo.getName());
        super.onSaveInstanceState(state);
    }

    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        // Qt can inherit the camera's immersive mode on resume. In that mode
        // the first edge swipe reveals system bars instead of going back.
        if (hasFocus)
            WindowCompat.getInsetsController(getWindow(), getWindow().getDecorView())
                .show(WindowInsetsCompat.Type.systemBars());
    }

    @Override protected void onNewIntent(Intent intent) {
        super.onNewIntent(new Intent(Intent.ACTION_MAIN));
        if (attached) receive(intent);
        else queue(intent);
    }

    private void queue(Intent intent) {
        launchingLink = Intent.ACTION_VIEW.equals(intent.getAction());
        pending = () -> receive(intent);
    }

    // Cold starts can receive an intent before the native library and QML are ready.
    public boolean attach() {
        runOnUiThread(() -> {
            attached = true;
            if (pending != null) pending.run();
            pending = null;
        });
        return launchingLink;
    }

    private void receive(Intent intent) {
        String action = intent.getAction();
        if (Intent.ACTION_VIEW.equals(action)) {
            String link = intent.getDataString();
            receivedLink(link != null && link.length() <= 8192 ? link : "");
            return;
        }
        boolean selection = Intent.ACTION_PROCESS_TEXT.equals(action);
        if (!selection && !Intent.ACTION_SEND.equals(action)) return;
        try {
            String type = intent.getType();
            if ("text/plain".equals(type)) {
                CharSequence text = intent.getCharSequenceExtra(
                    selection ? Intent.EXTRA_PROCESS_TEXT : Intent.EXTRA_TEXT);
                clearImage();
                receivedInput(text == null ? "" : text.toString(), 0, "", true);
            } else if (!selection && type != null && type.startsWith("image/")) {
                ClipData clip = intent.getClipData();
                Uri uri = clip != null && clip.getItemCount() > 0 ? clip.getItemAt(0).getUri() : null;
                load(uri, null, true);
            }
        } catch (RuntimeException invalid) {
            inputFailed(false);
        }
    }

    public void pick(boolean camera) {
        runOnUiThread(() -> {
            try {
                if (!camera) {
                    Intent picker = Build.VERSION.SDK_INT >= 33
                        ? new Intent(MediaStore.ACTION_PICK_IMAGES)
                        : new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE);
                    startActivityForResult(picker.setType("image/*"), PICK);
                    return;
                }
                File directory = new File(getCacheDir(), "camera");
                directory.mkdirs();
                photo = File.createTempFile("photo-", ".jpg", directory);
                Uri output = FileProvider.getUriForFile(this, getPackageName() + ".camera", photo);
                Intent intent = new Intent(MediaStore.ACTION_IMAGE_CAPTURE)
                    .putExtra(MediaStore.EXTRA_OUTPUT, output)
                    .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
                intent.setClipData(ClipData.newRawUri("photo", output));
                startActivityForResult(intent, CAMERA);
            } catch (IOException | RuntimeException error) {
                if (photo != null) photo.delete();
                photo = null;
                inputFailed(camera);
            }
        });
    }

    public void pickGlossary(String name) {
        runOnUiThread(() -> {
            boolean saving = !name.isEmpty();
            Intent intent = new Intent(saving ? Intent.ACTION_CREATE_DOCUMENT : Intent.ACTION_OPEN_DOCUMENT)
                .addCategory(Intent.CATEGORY_OPENABLE).setType("application/json");
            if (saving) intent.putExtra(Intent.EXTRA_TITLE, name);
            try {
                startActivityForResult(intent, saving ? SAVE_GLOSSARY : OPEN_GLOSSARY);
            } catch (RuntimeException error) {
                documentPicked(saving, "");
            }
        });
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        if (request == OPEN_GLOSSARY || request == SAVE_GLOSSARY) {
            // Never replay a document write after a restart or a cancelled picker.
            if (attached && result == RESULT_OK) {
                Uri uri = data == null ? null : data.getData();
                documentPicked(request == SAVE_GLOSSARY, uri == null ? "" : uri.toString());
            }
            return;
        }
        if (request != CAMERA && request != PICK) {
            super.onActivityResult(request, result, data);
            return;
        }
        File file = request == CAMERA ? photo : null;
        if (request == CAMERA) photo = null;
        if (result != RESULT_OK) {
            if (file != null) file.delete();
            return;
        }
        Uri uri = data == null ? null : data.getData();
        // A process restart during the camera/picker round trip may precede attach().
        if (attached) load(uri, file, false);
        else pending = () -> load(uri, file, false);
    }

    private static byte[] encode(Bitmap image) throws IOException {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        if (!image.compress(Bitmap.CompressFormat.JPEG, 92, bytes)) throw new IOException();
        return bytes.toByteArray();
    }

    private void load(Uri uri, File file, boolean external) {
        if (file == null && (uri == null || !"content".equals(uri.getScheme()))) {
            inputFailed(false);
            return;
        }
        final int token = ++generation;
        bitmap = null;
        worker.execute(() -> {
            try {
                ImageDecoder.Source source = file != null ? ImageDecoder.createSource(file)
                    : ImageDecoder.createSource(getContentResolver(), uri);
                Bitmap image = ImageDecoder.decodeBitmap(source, (decoder, info, ignored) -> {
                    int w = info.getSize().getWidth(), h = info.getSize().getHeight();
                    float scale = Math.min(1f, 2560f / Math.max(w, h));
                    decoder.setAllocator(ImageDecoder.ALLOCATOR_SOFTWARE);
                    decoder.setTargetSize(Math.max(1, Math.round(w * scale)), Math.max(1, Math.round(h * scale)));
                });
                float scale = Math.min(1f, 1200f / Math.max(image.getWidth(), image.getHeight()));
                Bitmap preview = Bitmap.createScaledBitmap(image, Math.max(1, Math.round(image.getWidth() * scale)),
                    Math.max(1, Math.round(image.getHeight() * scale)), true);
                String url = "data:image/jpeg;base64," + Base64.encodeToString(encode(preview), Base64.NO_WRAP);
                runOnUiThread(() -> {
                    if (token != generation) return;
                    bitmap = image;
                    receivedInput("", token, url, external);
                });
            } catch (IOException | RuntimeException error) {
                runOnUiThread(() -> { if (token == generation) inputFailed(file != null); });
            } finally {
                if (file != null) file.delete();
            }
        });
    }

    private static TextRecognizer recognizer(String language) {
        switch (language) {
            case "eng": return TextRecognition.getClient(TextRecognizerOptions.DEFAULT_OPTIONS);
            case "jpn": return TextRecognition.getClient(new JapaneseTextRecognizerOptions.Builder().build());
            case "kor": return TextRecognition.getClient(new KoreanTextRecognizerOptions.Builder().build());
            default: return TextRecognition.getClient(new ChineseTextRecognizerOptions.Builder().build());
        }
    }

    public void process(long id, int token, float left, float top, float right, float bottom,
                        boolean direct, String language) {
        runOnUiThread(() -> {
            Bitmap source = bitmap;
            if (source == null || generation != token) {
                complete(id, "", null);
                return;
            }
            worker.execute(() -> {
                try {
                    int w = source.getWidth(), h = source.getHeight();
                    int x = Math.round(w * left), y = Math.round(h * top);
                    Bitmap region = Bitmap.createBitmap(source, x, y, Math.round(w * right) - x, Math.round(h * bottom) - y);
                    if (direct) {
                        complete(id, "", encode(region));
                        return;
                    }
                    TextRecognizer reader = recognizer(language);
                    reader.process(InputImage.fromBitmap(region, 0)).addOnCompleteListener(task -> {
                        reader.close();
                        complete(id, task.isSuccessful() ? task.getResult().getText() : "", null);
                    });
                } catch (IOException | RuntimeException error) {
                    complete(id, "", null);
                }
            });
        });
    }

    public void clearImage() {
        runOnUiThread(() -> {
            ++generation;
            bitmap = null;
        });
    }

    public void returnToSource() {
        runOnUiThread(() -> moveTaskToBack(true));
    }

    public String readKeys() { return KeyStoreItem.read(this); }
    public boolean writeKeys(String data) { return KeyStoreItem.write(this, data); }

    @Override protected void onDestroy() {
        ++generation;
        worker.shutdown();
        super.onDestroy();
    }
}
