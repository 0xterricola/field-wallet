# LP-0021 evidence for Field Wallet 0.2.0

**Published. Qualification remains open.** This review covers the [frozen source](https://github.com/0xterricola/field-wallet/tree/9d05c3139cb1731c495afa55bf9bd60a797c811a) against [LP-0021](https://github.com/logos-co/lambda-prize/blob/master/prizes/LP-0021.md) ([reviewed revision](https://github.com/logos-co/lambda-prize/blob/a44217dadb13423221346b0a7e6790d0641df171/prizes/LP-0021.md)). See the [FURPS assessment](FURPS_SELF_ASSESSMENT.md) for each technical criterion and the [evaluator walkthrough](EVALUATOR_DEMO.md) for reproduction.

The main functional gap concerns **generic contract effects**. A decoded instruction and a risk warning cannot tell the user which assets or allowances a program will change. Independent adoption, rights clearance and a complete clean demo also remain open.

## Publishing

Use one descriptor in Basecamp or `lgpd`. The [Terricola catalog](https://terricola.wei.limo/logos-catalog.json) and the [logos-repo.json URL for submission](https://raw.githubusercontent.com/0xterricola/terricola-modules/refs/heads/main/logos-repo.json) returned identical content. Both point to the [live index](https://github.com/0xterricola/terricola-modules/releases/download/index/index.json). Check the public signer DID against the [frozen release configuration](https://github.com/0xterricola/terricola-modules/blob/ddbfb6a25665f76fc91a1eaf47ff8226cfc79734/field-release.json). Expect fingerprint **4E01 A993 CC37 B601**. Basecamp may display `publisher-5711884f54b90166`.

Each release contains darwin-arm64 and linux-amd64 variants. The index matches GitHub asset sizes and SHA-256 digests and names the expected signer for all four packages. The publisher recorded signature and archive checks. Clean Basecamp installation and launch of these bytes remain unverified here.

| Signed LGX release | Type | SHA-256 |
| --- | --- | --- |
| [field_wallet-v0.2.0](https://github.com/0xterricola/terricola-modules/releases/tag/field_wallet-v0.2.0) | core | `b14f0971d1ab957385b5a1d1d25637da25e34e0f27ff6bf9f69fbbd1c50c1743` |
| [field_wallet_ui-v0.2.0](https://github.com/0xterricola/terricola-modules/releases/tag/field_wallet_ui-v0.2.0) | ui_qml | `aa8e04fe7defc86fa078e2d72e138b09c11be8282c61cda6860f2e43ad5a0c89` |
| [testimonial-v0.2.0](https://github.com/0xterricola/terricola-modules/releases/tag/testimonial-v0.2.0) | core | `e9bd55cd2add10562f6879078a23a21ea9c29e203b23ac46df7b80a867084a6e` |
| [testimonial_ui-v0.2.0](https://github.com/0xterricola/terricola-modules/releases/tag/testimonial_ui-v0.2.0) | ui_qml | `37b10b49366838e6d50a61feb090c23262699c55945d5599c7d1621584e1bbc7` |

[Terricola Modules](https://github.com/0xterricola/terricola-modules) forks the required release base. Its [workflow](https://github.com/0xterricola/terricola-modules/blob/ddbfb6a25665f76fc91a1eaf47ff8226cfc79734/.github/workflows/release-field.yml) uses a [pinned fork](https://github.com/0xterricola/logos-modules-release-action/commit/fe08bad8e66f229707bd0e67083cf526843188b5) of the named Logos release action. Confirm with evaluators whether this meets the publishing requirement before claiming compliance.

## Adoption

No qualifying set is documented for any row. Count genuine activity independent of the team. Exclude Logos service providers, contractors and subcontractors (Logos CCs). Evaluators inspect history and discount manufactured activity. Screenshots are optional.

| Required evidence | What to supply with the solution |
| --- | --- |
| 10 independent developers | Each must publish a functional SDK-based Basecamp UI module. Link each catalog app and public mainstream forge repository with genuine development over time. Developers must be independent of each other and the team. Prospects, examples, mobile-only and headless integrations do not qualify. |
| 150 on-chain testimonials from at least 150 distinct accounts | Link official-zone Testimonial records with text clearly identifying Field. Verify the [submission ID](../programs/testimonial-v2/protocol.rs#L3-L7) below. Accounts without prior unrelated activity carry little weight. |
| At least two months, at least 30 new testimonials in each | Give monthly counts backed by chain timestamps and links to the [official explorer](https://explorer.testnet.lez.logos.co/). Deduplicate accounts across the full period. |
| 30 Discord testimonials | Link genuine descriptions of actual use with credible account histories. |
| 30 Twitter/X testimonials | Supply the same evidence independently for X. |
| macOS and Linux | Document real use or installs on both platforms across the adoption evidence. Package availability alone proves neither. |

Field submission ID (32 bytes, hexadecimal)
`f0b52a488ca929b0f4af04f29ba87ba2eea4e4390a2d3d8852f20008dfd8c0fc`

## Eligibility and submission

1. **Resolve rights first.** The public [repository](../README.md) contains the wallet, CLI, GUI, SDK and Testimonial. Field offers original code under [MIT](../LICENSE-MIT) and [Apache-2.0](../LICENSE-APACHE). The [notices](../THIRD_PARTY_NOTICES.md) list exclusions and open questions. Maintainers must establish originality and permission to dual-license all submitted artefacts and make the grants in [Terms §§4–7](https://github.com/logos-co/lambda-prize/blob/master/TERMS.md). Verify authority, eligibility, sanctions compliance and accuracy for every participant. Logos CCs cannot participate. Submissions are public and non-confidential.
2. **Demonstrate the product.** Provide a narrated video showing key setup, multiple accounts including private, LEZ send and receive, fungible tokens and Testimonial through SDK connection, account selection, approval and on-chain creation. Evaluators must be able to clone and run the demo script unchanged. Neither the complete video nor a clean full replay is established here. Be ready for technical authorship questions.
3. **Submit only with evidence.** Use the [solution template](https://github.com/logos-co/lambda-prize/blob/master/solutions/LP-0000.md) in `solutions/LP-0021.md`. Include submitter, summary, repository and descriptor, architecture, alternatives and failures, Logos stack rationale, criterion checklist, FURPS, demo, adoption links and terms confirmation. Follow the [submission and evaluation policies](https://github.com/logos-co/lambda-prize/blob/master/README.md#submitting-a-solution) for a PR titled `Solution: LP-0021 — <Short Description>`. Maximum three submissions per builder/team and one submission/review per week. Initial feedback is pass/fail.
4. **Check current rules.** LP-0021 and the README specify the first qualifying PR by opening time. Terms §7.2 says timing does not affect evaluation. Seek clarification before relying on priority. Logos may decline incomplete entries and retains discretion over awards.

Funding method is discretionary. A faucet, NFTs, hardware wallets, portfolio analytics, price feeds, fiat ramps, app marketplace, a new token program and blockchain-layer or multi-zone features are outside the required scope.
