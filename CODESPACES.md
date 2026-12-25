# Build and upload Fotoday in GitHub Codespaces

Your Windows laptop only needs a browser. The C++ build and Docker image run inside GitHub Codespaces.

## Updating an existing Fotoday Codespace to 0.2.0

1. Download and attach/extract the supplied `fotoday-codespaces-0.2.0.zip` into your repository workspace.
2. In the Codespaces terminal, from the repository root, run:

```bash
unzip -o fotoday-codespaces-0.2.0.zip
cp -a fotoday-codespaces/. .
rm -rf fotoday-codespaces
```

3. Build and test the updated source:

```bash
make clean
make
make test
```

4. Build the upload image:

```bash
docker build --platform linux/amd64 -t fotoday:0.2.0 .
```

The MachinePlay CLI also builds the Dockerfile during upload, so a separate Docker build is a useful pre-check but not mandatory.

## Uploading the new version to MachinePlay

From the directory containing `Dockerfile`, run:

```bash
machineplay login
machineplay upload
```

At `engine name [fotoday]:`, press **Enter** to keep `fotoday` lowercase. At the version prompt, enter `0.2.0`. Each upload creates a new version; it does not erase the previously uploaded version.

Keep the MachinePlay token private. Enter it only into the CLI prompt and do not paste it into chat or commit it to GitHub.

## If the Codespace needs rebuilding

The project uses an Ubuntu 24.04 devcontainer and Docker-in-Docker. In the editor, press `Ctrl+Shift+P`, run **Codespaces: Rebuild Container**, and then verify Docker:

```bash
docker version
```

The output should show both Client and Server sections.

## Notes

- The `.devcontainer/devcontainer.json` requests a 2-core, 8-GB, 32-GB Codespace. These are cloud-machine requirements, not requirements for your Windows laptop.
- Commit and push the extracted project files to GitHub when you are ready. Uploading to MachinePlay uses the current Codespace directory and does not automatically sync the GitHub repository.
- Stop the Codespace when you are finished to avoid using additional compute time.
- Fotoday 0.2.0 is an improved prototype, not a verified 2627-Elo engine. See `README.md` for current limitations.
