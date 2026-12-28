package io.underlined.app;

import android.app.Activity;
import android.content.ClipData;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;

// TextView uses startActivityForResult. Finish that request without modifying the selection,
// and always deliver input to Qt in its own task, including when Qt is already running.
public final class ReceiveActivity extends Activity {
    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        Intent source = getIntent();
        try {
            String action = source.getAction();
            boolean selection = Intent.ACTION_PROCESS_TEXT.equals(action);
            if (!selection && !Intent.ACTION_SEND.equals(action)) return;

            Intent target = new Intent(this, MainActivity.class).setAction(action).setType(source.getType())
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP);
            if ("text/plain".equals(source.getType())) {
                String extra = selection ? Intent.EXTRA_PROCESS_TEXT : Intent.EXTRA_TEXT;
                CharSequence text = source.getCharSequenceExtra(extra);
                target.putExtra(extra, text == null ? "" : text.toString());
            } else if (!selection && source.getType() != null && source.getType().startsWith("image/")) {
                Uri uri = imageUri(source);
                if (uri != null && "content".equals(uri.getScheme())) {
                    target.setClipData(ClipData.newRawUri("image", uri));
                    target.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                }
            } else {
                return;
            }
            startActivity(target);
        } catch (RuntimeException invalid) {
            // Malformed parcelables or grants from another app must not crash the Qt process.
        } finally {
            finish();
        }
    }

    @SuppressWarnings("deprecation")
    private Uri imageUri(Intent intent) {
        Uri uri = intent.getParcelableExtra(Intent.EXTRA_STREAM);
        ClipData clip = intent.getClipData();
        if (uri == null && clip != null && clip.getItemCount() > 0)
            uri = clip.getItemAt(0).getUri();
        return uri;
    }
}
