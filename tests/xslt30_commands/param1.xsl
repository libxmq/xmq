<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
<xsl:strip-space elements="*"/><xsl:param name="d"/>
<xsl:template match="/"><o><xsl:copy-of select="$d"/></o></xsl:template></xsl:stylesheet>
