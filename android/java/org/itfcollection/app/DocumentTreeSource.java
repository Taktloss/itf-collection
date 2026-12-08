package org.itfcollection.app;

import android.content.ContentResolver;
import android.content.Context;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;

import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * Ein per Ordnerauswahl (ACTION_OPEN_DOCUMENT_TREE) gewählter Ordner als
 * Quelle für den Texturpaket-Import. Pfade sind relativ zum gewählten Ordner.
 */
final class DocumentTreeSource implements TexturePackImport.Source {
    private final ContentResolver resolver;
    private final Uri tree;
    private final Map<String, String> documents = new LinkedHashMap<>();  // Pfad -> Dokument-ID

    DocumentTreeSource(Context ctx, Uri tree) {
        this.resolver = ctx.getContentResolver();
        this.tree = tree;
    }

    @Override
    public List<String> paths() throws IOException {
        if (documents.isEmpty()) collect(DocumentsContract.getTreeDocumentId(tree), "");
        return new ArrayList<>(documents.keySet());
    }

    private void collect(String parentId, String rel) throws IOException {
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, parentId);
        String[] columns = {
                DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE,
        };
        List<String[]> dirs = new ArrayList<>();
        try (Cursor c = resolver.query(children, columns, null, null, null)) {
            if (c == null) throw new IOException("Ordner lässt sich nicht lesen.");
            while (c.moveToNext()) {
                String id = c.getString(0), name = c.getString(1), mime = c.getString(2);
                String path = rel.isEmpty() ? name : rel + "/" + name;
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) dirs.add(new String[] {id, path});
                else documents.put(path, id);
            }
        }
        for (String[] d : dirs) collect(d[0], d[1]);
    }

    @Override
    public InputStream open(String path) throws IOException {
        String id = documents.get(path);
        if (id == null) throw new IOException("Datei fehlt: " + path);
        InputStream in = resolver.openInputStream(DocumentsContract.buildDocumentUriUsingTree(tree, id));
        if (in == null) throw new IOException("Datei lässt sich nicht öffnen: " + path);
        return in;
    }
}
