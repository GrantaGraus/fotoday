# Build and upload Fotoday 1.0.0 in GitHub Codespaces

Your Windows laptop only needs a browser. The C++ build and Docker image run inside GitHub Codespaces.

## Update an existing Codespace to 1.0.0

From the repository root in the Codespaces terminal, check for uncommitted work and then update the checked-out main branch:

```bash
git status --short
git pull --ff-only origin main
```

Commit or stash any local changes before pulling if the working tree is not clean.

## Build and test

Run:

```bash
make clean
make
make test
```

The UCI handshake should identify the engine as `Fotoday 1.0.0`.

## Build the Docker image

Build the versioned upload image:

```bash
docker build --platform linux/amd64 -t fotoday:1.0.0 .
```

The Docker image includes OCI metadata identifying its title, description, and version.

The MachinePlay CLI also builds the Dockerfile during upload, so a separate Docker build is a useful pre-check but is not mandatory.

## Uploading 1.0.0 to MachinePlay

From the directory containing `Dockerfile`, run:

```bash
machineplay login
machineplay upload
```

At the prompts, use the lowercase engine name `fotoday` and enter `1.0.0` as the version label. Each upload creates a new version; it does not erase the previously uploaded version.

Keep the MachinePlay token private. Enter it only into the CLI prompt and do not paste it into chat or commit it to GitHub.

## If the Codespace needs rebuilding

The project uses an Ubuntu 24.04 devcontainer and Docker-in-Docker. In the editor, press `Ctrl+Shift+P`, run **Codespaces: Rebuild Container**, and then verify Docker:

```bash
docker version
```

The output should show both Client and Server sections.

## Notes

- The `.devcontainer/devcontainer.json` requests a 2-core, 8-GB, 32-GB Codespace. These are cloud-machine requirements, not requirements for your Windows laptop.
- Commit and push the project files to GitHub when you are ready. Uploading to MachinePlay uses the current Codespace directory and does not automatically sync the GitHub repository.
- Stop the Codespace when you are finished to avoid using additional compute time.
- Fotoday 1.0.0 does not claim a particular Elo rating. See `README.md` for current limitations.
