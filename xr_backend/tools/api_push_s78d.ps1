# S82 SAFETY: this legacy script listed xr_backend/OpenGLBackend_tile.cpp as a push target -
# that file is LOCAL-ONLY (closed source, purged from GitHub history). It must never be pushed.
# Use api-push-files.ps1 with an explicit safe file list instead.
Write-Error 'Refusing to run: legacy script could re-publish the closed-source backend file.'
exit 1
