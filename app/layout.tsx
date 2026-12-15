import type { Metadata } from "next";
import "./globals.css";

export const metadata: Metadata = {
  title: "jsdeob",
  description: "Désobfuscation JavaScript automatique, sans exécuter le script.",
};

export default function RootLayout({ children }: LayoutProps<"/">) {
  return (
    <html lang="fr" className="h-full">
      <body className="h-full overflow-hidden">{children}</body>
    </html>
  );
}
