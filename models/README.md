# Publishing a model for Fae

MootStone fetches a model only when it is in a list signed with a key that the app was built with. It trusts no server. This is how a model gets into that list. `scripts/publish-model.py` does the work.

## Once

1. **A place.** Make a Cloudflare R2 bucket with an address of your own, such as `models.example.com`. In the repository's settings, set the variables `MODELS_PUBLIC` (`https://models.example.com`), `R2_ENDPOINT` (`https://ACCOUNT.r2.cloudflarestorage.com`), `R2_BUCKET` and, for the second copy on Hugging Face, `MODELS_HUGGING_FACE` (`OWNER/REPO`).
2. **Its keys.** Make an environment named `models`, apart from the `release` one that signs the app. In it, set the secrets `R2_ACCESS_KEY_ID` and `R2_SECRET_ACCESS_KEY`, allowed to write to that bucket only, and `HF_TOKEN`, allowed to write to that one repository only. Let the environment run only from `main`, and only after somebody has approved it.
3. **Two keys to sign with**, one of them a spare that is kept somewhere else. Make them on a computer that only you use, and never put them on GitHub: whoever has one decides what every copy of MootStone fetches.

   ```bash
   openssl genpkey -algorithm ed25519 -aes256 -out main.pem
   ```

   ```bash
   scripts/publish-model.py public main.pem
   ```

   Put the public half of both into `models/keys`, as `main:…` and `spare:…`, and into `apps/mootstone/gift.blood` with the address of the list, `https://models.example.com/models.json`. A copy of the app that is built after that offers the model on Fae's page.

## For each model

1. **Send it.** Run the *Publish a model* workflow with the model's address, its SHA-256 and the rest. The address has to name one fixed version, not `main`. It cuts the model into pieces, puts them on R2 and Hugging Face, fetches the whole model back from both as MootStone does, and leaves a file named `model.json`.
2. **Try it.** Run Fae's own evaluation with the model. One that understands less than the one before is not released. Nothing does this for you.
3. **Sign it**, on the computer that has the key:

   ```bash
   scripts/publish-model.py sign model.json --key main.pem --keys models/keys --to models
   ```

4. **Open a pull request** with `models/models.json` and `models/models.json.sig`. Whoever reviews it sees what every copy of MootStone is going to be offered.
5. **Publish the list.** Once that is merged, run the *Publish the list of models* workflow. It checks the signature with the keys in `models/keys`, fetches everything once more, and only then puts the list where the app looks.

A list ends after 400 days. Then MootStone fetches nothing new from it, and what is installed goes on working. To give it a new end, sign without a model and do steps 4 and 5.
