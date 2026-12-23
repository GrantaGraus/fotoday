# Build Fotoday in GitHub Codespaces (no local Docker or WSL required)

This project is intended for GitHub Codespaces. Your Windows laptop only needs a browser. The Codespace provides a remote Linux environment with the Docker-in-Docker dev-container feature needed to build and upload the engine image.

## 1. Create a private GitHub repository

1. Sign in to your personal GitHub account.
2. Create a repository named `fotoday` and choose **Private**.
3. Check **Add a README file** so the repository has a branch to create a Codespace from.
4. Create the repository.

## 2. Upload the starter ZIP

1. On your new repository, select **Add file** > **Upload files**.
2. Upload the single file `fotoday-codespaces-0.1.zip`.
3. Commit the upload to the default branch.

Uploading the ZIP as one file avoids issues with Windows hiding the `.devcontainer` folder. The next steps extract the project in the Codespace and commit the actual project files.

## 3. Create a Codespace

1. In your repository, select **Code** > **Codespaces** > **Create codespace on main** (use your repository's default branch name if it is not `main`).
2. If GitHub offers **New with options**, choose a machine with at least **2 cores, 8 GB RAM, and 32 GB storage**. The repository's `.devcontainer/devcontainer.json` also declares these minimum requirements, but it is inside the ZIP until the next step, so choose the machine explicitly now.
3. Create the Codespace and wait for the browser editor to open.

GitHub personal Free accounts currently include 120 Codespaces core-hours and 15 GB-month of storage. A 2-core machine uses 2 core-hours per active hour, so the included compute allowance is up to 60 active hours per month. GitHub blocks usage that would exceed the included quota unless you add a payment method and spending limit. Check **Settings > Billing and licensing > Usage** before and during use.

## 4. Extract the project inside the Codespace

Open the Codespaces terminal (**Terminal** > **New Terminal**) and run these commands from the repository root:

```bash
unzip fotoday-codespaces-0.1.zip
cp -a fotoday-codespaces/. .
rm -rf fotoday-codespaces fotoday-codespaces-0.1.zip

git add -A
git commit -m "Add Fotoday engine project"
git push
```

The `cp -a` command copies hidden files too, including `.devcontainer/devcontainer.json`.

## 5. Rebuild the Codespace container

The repository now contains the Docker-in-Docker configuration. In the browser editor:

1. Press `Ctrl+Shift+P`.
2. Type `Codespaces: Rebuild Container`.
3. Select it and allow the rebuild to finish.

This applies the dev-container configuration. The Codespace was already created with a 2-core/8-GB machine; rebuilding adds the Docker tools inside the development container.

## 6. Verify Docker and build Fotoday

In a new terminal, run:

```bash
docker version
```

The output should include both **Client** and **Server** sections. Then run:

```bash
make clean
make
make test
```

To build the Docker image:

```bash
docker build --platform linux/amd64 -t fotoday:prototype-0.1 .
```

Test that the container speaks UCI:

```bash
printf 'uci\nisready\nposition startpos\ngo depth 3\nquit\n' | docker run --rm -i fotoday:prototype-0.1
```

## 7. Install the MachinePlay CLI when ready to upload

The CLI requires Python 3.12 or newer. In the Codespace terminal, run:

```bash
uv python install 3.12
uv tool install --python 3.12 machineplay
```

Then authenticate:

```bash
machineplay login
```

Complete the browser-based token flow. Keep the token private; do not commit it to GitHub or paste it into chat.

From the directory containing `Dockerfile`, run:

```bash
machineplay upload
```

Use the stable engine name `Fotoday` and version `prototype-0.1` when prompted. Follow the live prompts if MachinePlay's early-alpha CLI has changed.

## 8. Stop the Codespace when finished

In GitHub, open the Codespaces menu and stop the Codespace, or use `Ctrl+Shift+P` and select **Codespaces: Stop Current Codespace**. Stopped Codespaces do not use compute time, but their stored files continue to count toward storage. Delete a Codespace only when you are sure you no longer need its uncommitted files.

## Notes

- Keep this repository private unless you intentionally want the source code to be public.
- Do not add MachinePlay authentication tokens or other secrets to the repository.
- Do not start a public MachinePlay runner from this Codespace unless you intentionally want to provide compute to other users.
- Fotoday 0.1 is a playable prototype, not a strong or fully validated tournament engine. See `README.md` for its current limitations.
