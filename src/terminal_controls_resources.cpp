extern int qInitResources_qmlcache_vnm_terminal_controls();

// Keep the app-support entry point used by existing native embeddings.
int qInitResources_qmlcache_vnm_terminal_app_support()
{
    return qInitResources_qmlcache_vnm_terminal_controls();
}
